/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * TurkScore (MuseScore Studio fork for Turkish makam music)
 */
#pragma once

// Makam: at startup TurkScore asks GitHub for its latest release. When that release is newer than
// this program (and the user has not skipped it), a window tells so, lists the release notes'
// "Bu sürümde" / "Yenilikler" section in short, and offers to open the release page. Without a
// connection nothing is shown.

#include <algorithm>
#include <memory>

#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QStringList>
#include <QTimer>

#include "iinteractive.h"
#include "settings.h"

#include "turkscoreversion.h"

namespace mu::appshell::makam {
inline constexpr const char* LATEST_RELEASE_API = "https://api.github.com/repos/bariskaraelma/TurkScore/releases/latest";
inline constexpr const char* RELEASES_PAGE = "https://github.com/bariskaraelma/TurkScore/releases/latest";
inline constexpr int UPDATE_CHECK_DELAY_MS = 3000;     // after the start page, so that the score opens first
inline constexpr int UPDATE_CHECK_TIMEOUT_MS = 15000;
inline constexpr int NEWS_MAX_ITEMS = 8;
inline constexpr int NEWS_ITEM_MAX_CHARS = 150;

// The version compared with the latest release. TURKSCORE_TEST_VERSION=0.2 in the environment
// pretends to be an older TurkScore, to try the window.
inline QString currentVersion()
{
    const QString test = qEnvironmentVariable("TURKSCORE_TEST_VERSION");
    return test.isEmpty() ? QString::fromUtf8(TURKSCORE_VERSION) : test;
}

inline const muse::Settings::Key& skippedVersionKey()
{
    static const muse::Settings::Key key("appshell", "makam/skippedUpdateVersion");
    return key;
}

// "turkscore-0.3", "v0.3.1", "0.3" -> { 0, 3, 1 }
inline QList<int> versionNumbers(const QString& version)
{
    QList<int> numbers;
    static const QRegularExpression number(QStringLiteral("\\d+"));
    const qsizetype start = version.indexOf(QRegularExpression(QStringLiteral("\\d")));
    if (start < 0) {
        return numbers;
    }
    for (const QString& part : version.mid(start).split(u'.')) {
        const QRegularExpressionMatch match = number.match(part);
        if (!match.hasMatch() || match.capturedStart() != 0) {
            break;
        }
        numbers << match.captured().toInt();
    }
    return numbers;
}

inline bool isNewerVersion(const QString& latest, const QString& current)
{
    const QList<int> a = versionNumbers(latest);
    const QList<int> b = versionNumbers(current);
    if (a.isEmpty() || b.isEmpty()) {
        return false;
    }
    for (qsizetype i = 0; i < std::max(a.size(), b.size()); ++i) {
        const int x = i < a.size() ? a[i] : 0;
        const int y = i < b.size() ? b[i] : 0;
        if (x != y) {
            return x > y;
        }
    }
    return false;
}

// One line of markdown as HTML: **bold**, `code`
inline QString inlineHtml(const QString& markdown)
{
    QString html = markdown.toHtmlEscaped();
    static const QRegularExpression bold(QStringLiteral("\\*\\*(.+?)\\*\\*"));
    static const QRegularExpression code(QStringLiteral("`([^`]+)`"));
    html.replace(bold, QStringLiteral("<b>\\1</b>"));
    html.replace(code, QStringLiteral("<i>\\1</i>"));
    return html;
}

// The first sentence of a release note item, at most NEWS_ITEM_MAX_CHARS long
inline QString shortItem(const QString& item)
{
    QString text = item.trimmed();
    static const QRegularExpression sentenceEnd(QStringLiteral("[.!?](\\s|$)"));
    const QRegularExpressionMatch end = sentenceEnd.match(text);
    if (end.hasMatch()) {
        text = text.left(end.capturedStart() + 1);
    }
    if (text.size() > NEWS_ITEM_MAX_CHARS) {
        const qsizetype space = text.lastIndexOf(u' ', NEWS_ITEM_MAX_CHARS);
        text = text.left(space > 0 ? space : NEWS_ITEM_MAX_CHARS) + QStringLiteral(" …");
    }
    // a bold lead that the cut has left open
    if (text.count(QStringLiteral("**")) % 2 != 0) {
        text += QStringLiteral("**");
    }
    return text;
}

// The "Yenilikler" / "Bu sürümde" section of the release notes as a short HTML list
inline QString newsHtml(const QString& body)
{
    const QStringList lines = body.split(QRegularExpression(QStringLiteral("\\r?\\n")));
    QStringList items;
    bool inSection = false;
    for (const QString& rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (line.startsWith(u'#')) {
            if (inSection) {
                break;
            }
            const QString heading = line.toLower();
            inSection = heading.contains(QStringLiteral("yenilik")) || heading.contains(QStringLiteral("bu sürümde"));
            continue;
        }
        if (!inSection || line.isEmpty()) {
            continue;
        }
        if (line.startsWith(QStringLiteral("- ")) || line.startsWith(QStringLiteral("* "))) {
            items << shortItem(line.mid(2));
        } else if (!items.isEmpty()) {
            break;  // the text after the list ("Lisans: …")
        }
    }
    if (items.isEmpty()) {
        return {};
    }
    QString html = QStringLiteral("<ul>");
    for (qsizetype i = 0; i < std::min<qsizetype>(items.size(), NEWS_MAX_ITEMS); ++i) {
        html += QStringLiteral("<li>") + inlineHtml(items[i]) + QStringLiteral("</li>");
    }
    if (items.size() > NEWS_MAX_ITEMS) {
        html += QStringLiteral("<li>…</li>");
    }
    return html + QStringLiteral("</ul>");
}

inline void showUpdate(const std::shared_ptr<muse::IInteractive>& interactive, const QJsonObject& release)
{
    const QString tag = release.value(QStringLiteral("tag_name")).toString();
    const QList<int> numbers = versionNumbers(tag);
    QStringList versionParts;
    for (int n : numbers) {
        versionParts << QString::number(n);
    }
    const QString version = versionParts.join(u'.');
    QString pageUrl = release.value(QStringLiteral("html_url")).toString();
    if (!pageUrl.startsWith(QStringLiteral("https://github.com/"))) {
        pageUrl = QString::fromUtf8(RELEASES_PAGE);
    }

    QString text = QString::fromUtf8("<p>Kullandığınız sürüm: %1 &nbsp;·&nbsp; Yeni sürüm: <b>%2</b></p>")
                   .arg(currentVersion().toHtmlEscaped(), version.toHtmlEscaped());
    const QString news = newsHtml(release.value(QStringLiteral("body")).toString());
    if (!news.isEmpty()) {
        text += QString::fromUtf8("<p><b>Yenilikler</b></p>") + news;
    }
    text += QString::fromUtf8("<p>İndirme sayfası tarayıcıda açılır; eski sürüm ve ayarlarınız yerinde kalır.</p>");

    enum { Download = int(muse::IInteractive::Button::CustomButton) + 1, Later, Skip };
    const muse::IInteractive::ButtonDatas buttons = {
        muse::IInteractive::ButtonData(Skip, "Bu sürümü atla", false, true),
        muse::IInteractive::ButtonData(Later, "Sonra"),
        muse::IInteractive::ButtonData(Download, "İndir", true),
    };

    interactive->info(QString::fromUtf8("TurkScore'un yeni sürümü var: %1").arg(version).toStdString(),
                      muse::IInteractive::Text(text.toStdString(), muse::IInteractive::TextFormat::RichText),
                      buttons, Download, {}, "TurkScore güncelleme")
    .onResolve(nullptr, [interactive, pageUrl, tag](const muse::IInteractive::Result& result) {
        if (result.isButton(Download)) {
            interactive->openUrl(QUrl(pageUrl));
        } else if (result.isButton(Skip)) {
            muse::settings()->setSharedValue(skippedVersionKey(), muse::Val(tag.toStdString()));
        }
    });
}

// Asks GitHub for the latest release a little after the start, and shows it if it is new
inline void checkForUpdateLater(const std::shared_ptr<muse::IInteractive>& interactive)
{
    static bool checked = false;  // once, also with more windows
    if (!interactive || checked) {
        return;
    }
    checked = true;
    QTimer::singleShot(UPDATE_CHECK_DELAY_MS, [interactive]() {
        auto* manager = new QNetworkAccessManager();
        QNetworkRequest request{ QUrl(QString::fromUtf8(LATEST_RELEASE_API)) };
        request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("TurkScore/%1").arg(QString::fromUtf8(TURKSCORE_VERSION)));
        request.setRawHeader("Accept", "application/vnd.github+json");
        request.setTransferTimeout(UPDATE_CHECK_TIMEOUT_MS);
        QNetworkReply* reply = manager->get(request);
        QObject::connect(reply, &QNetworkReply::finished, manager, [interactive, manager, reply]() {
            reply->deleteLater();
            manager->deleteLater();
            if (reply->error() != QNetworkReply::NoError) {
                return;
            }
            const QJsonObject release = QJsonDocument::fromJson(reply->readAll()).object();
            const QString tag = release.value(QStringLiteral("tag_name")).toString();
            // only TurkScore's own releases ("bona-…" is the speech package, see bonamodel.cpp)
            if (!tag.startsWith(QStringLiteral("turkscore-")) || release.value(QStringLiteral("draft")).toBool() || release.value(QStringLiteral("prerelease")).toBool()) {
                return;
            }
            if (!isNewerVersion(tag, currentVersion())) {
                return;
            }
            if (QString::fromStdString(muse::settings()->value(skippedVersionKey()).toString()) == tag) {
                return;
            }
            showUpdate(interactive, release);
        });
    });
}
}
