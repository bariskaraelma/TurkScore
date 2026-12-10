/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * TurkScore (MuseScore Studio fork for Turkish makam music)
 */
#pragma once

// Makam: TurkScore's own score files, .tscz (zipped, like .mscz) and .tscx (an uncompressed folder,
// like .mscx), open with TurkScore on a double click (the user chose the suffixes, 2026-12-09).
// TurkScore is a portable program without an installer, so at every start it binds them to its own
// exe for the current user (HKEY_CURRENT_USER\Software\Classes, no administrator needed). The value
// is written only when it differs, so a moved TurkScore folder takes the binding along. The .mscz
// and .mscx bindings (an installed MuseScore's) are never touched.

#include <QtGlobal>

#ifdef Q_OS_WIN
#include <QCoreApplication>
#include <QDir>
#include <QLibrary>
#include <QSettings>
#include <QString>

#include "log.h"
#endif

namespace mu::appshell::makam {
#ifdef Q_OS_WIN
struct TurkScoreFileType {
    const char* suffix;        // ".tscz"
    const char* progId;        // "TurkScore.tscz"
    const char* description;   // shown in Explorer's Type column
    int iconIndex;             // the icon in the exe (share/icons/windows_icons.rc): 1 = MsczIcon, 2 = MscxIcon
};

inline bool setRegistryValue(QSettings& classes, const QString& key, const QString& value)
{
    if (classes.value(key).toString() == value) {
        return false;
    }
    classes.setValue(key, value);
    return true;
}

inline void registerTurkScoreFileTypes()
{
    static const TurkScoreFileType TYPES[] = {
        { ".tscz", "TurkScore.tscz", "TurkScore eseri", 1 },
        { ".tscx", "TurkScore.tscx", "TurkScore eseri (sıkıştırılmamış klasör)", 2 },
    };

    const QString exe = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    QSettings classes("HKEY_CURRENT_USER\\Software\\Classes", QSettings::NativeFormat);

    bool changed = false;
    for (const TurkScoreFileType& type : TYPES) {
        const QString suffix = QString::fromLatin1(type.suffix);
        const QString progId = QString::fromLatin1(type.progId);

        changed |= setRegistryValue(classes, suffix + "/.", progId);
        changed |= setRegistryValue(classes, suffix + "/OpenWithProgids/" + progId, QString());
        changed |= setRegistryValue(classes, progId + "/.", QString::fromUtf8(type.description));
        changed |= setRegistryValue(classes, progId + "/DefaultIcon/.", "\"" + exe + "\"," + QString::number(type.iconIndex));
        changed |= setRegistryValue(classes, progId + "/shell/open/command/.", "\"" + exe + "\" \"%1\"");
    }
    classes.sync();

    if (classes.status() != QSettings::NoError) {
        LOGW() << "Makam: could not register .tscz / .tscx";
        return;
    }

    if (changed) {
        // tell Explorer, so that the icons and the double click change at once
        // (SHChangeNotify from shell32, resolved at run time to keep <shlobj.h> out of the unity build)
        using SHChangeNotifyFn = void (__stdcall*)(long, unsigned int, const void*, const void*);
        constexpr long SHCNE_ASSOCCHANGED = 0x08000000L;
        constexpr unsigned int SHCNF_IDLIST = 0x0000;
        if (auto notify = reinterpret_cast<SHChangeNotifyFn>(QLibrary::resolve("shell32", "SHChangeNotify"))) {
            notify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
        }
        LOGI() << "Makam: .tscz / .tscx open with " << exe;
    }
}

#else
inline void registerTurkScoreFileTypes() {}   // the Mac binds them in Info.plist
#endif
}
