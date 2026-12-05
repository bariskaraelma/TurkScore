/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Makam: model of the "Bona" window, see bonamodel.h
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include "bonamodel.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextStream>
#include <QThread>
#include <QUrl>

#include "settings.h"
#include "types/translatablestring.h"

#include "engraving/dom/chord.h"
#include "engraving/dom/chordrest.h"
#include "engraving/dom/clef.h"
#include "engraving/dom/makamdata.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/note.h"
#include "engraving/dom/instrument.h"
#include "engraving/dom/part.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/select.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/tempo.h"
#include "engraving/dom/timesig.h"
#include "engraving/dom/utils.h"
#include "engraving/style/style.h"
#include "engraving/types/constants.h"
#include "engraving/editing/makamtuner.h"

using namespace mu::notation;

namespace {
const muse::Settings::Key BONA_GRID_KEY("makam", "makam/bonaGrid");
const muse::Settings::Key BONA_LATENCY_KEY("makam", "makam/bonaLatencyMs");
const muse::Settings::Key BONA_TEMPO_KEY("makam", "makam/bonaTempo");
const muse::Settings::Key BONA_SYLLABLES_KEY("makam", "makam/bonaSyllables");

// The TurkScore Bona package (speech recognition): whisper.cpp and a model in the bona folder
// next to the program
constexpr const char* SPEECH_DOWNLOAD_PAGE = "https://github.com/bariskaraelma/TurkScore/releases";
constexpr const char* SPEECH_PROMPT = "do re mi fa sol la si";
// its releases: tagged "bona-<sürüm>", never marked latest (that is TurkScore's own, "turkscore-…");
// the installed one says its version in bona/surum.txt
constexpr const char* SPEECH_RELEASES_API = "https://api.github.com/repos/bariskaraelma/TurkScore/releases?per_page=50";
constexpr const char* SPEECH_TAG_PREFIX = "bona-";
constexpr const char* SPEECH_VERSION_FILE = "surum.txt";
constexpr int SPEECH_UPDATE_TIMEOUT_MS = 15000;
constexpr int SPEECH_TIMEOUT_MS = 10 * 60 * 1000;
constexpr double FILE_MIN_SPACING_SECS = 0.12;
constexpr int MIN_GRID_VALUE = 16;     // a recording from a file is placed on 16ths at least
constexpr int WRITE_STEP_MEASURES = 2;   // written on the screen this many measures at a time …
constexpr int WRITE_STEP_MS = 450;       // … this often
constexpr int PASSAGE_CHECK_MS = 1000;   // the usul and the donanım of the selection, looked at again

constexpr int MIN_TEMPO = 30;
constexpr int MAX_TEMPO = 200;
constexpr double MIN_SPEED = 0.1;   // the limits of the playback speed slider
constexpr double MAX_SPEED = 3.0;

constexpr int LA_STEP = 5 * 7 + 5;   // La of the middle octave (A4): the pitch without taught syllables
constexpr int MIDDLE_LINE = 4;       // staff position of the middle line (half spaces from the top line)

//! "1.2" newer than "1.1" (missing parts are 0)
bool isNewerVersion(const QString& a, const QString& b)
{
    const QStringList x = a.split(u'.');
    const QStringList y = b.split(u'.');
    for (qsizetype i = 0; i < std::max(x.size(), y.size()); ++i) {
        const int p = i < x.size() ? x[i].toInt() : 0;
        const int q = i < y.size() ? y[i].toInt() : 0;
        if (p != q) {
            return p > q;
        }
    }
    return false;
}

//! the step of a degree (do 0 … si 6) nearest to the reference step
int nearestStep(int degree, int reference)
{
    const int octave = static_cast<int>(std::lround((reference - degree) / 7.0));
    return degree + 7 * octave;
}

//! where the writing starts: the measure of the selection; with nothing selected, on the first
//! staff that is not the usul's, the first measure, or the one after the last measure with notes
//! (the user: "hiç ölçü seçilmezse 1. ölçüden … yazılı ölçüler varsa sıradaki boş ölçüden");
//! false if no measure is left
bool passageStart(mu::engraving::Score* score, mu::engraving::Fraction& tick, mu::engraving::staff_idx_t& staffIdx,
                  bool& selected)
{
    using namespace mu::engraving;

    const Selection& selection = score->selection();
    selected = true;
    if (selection.isRange()) {
        tick = selection.tickStart();
        staffIdx = selection.staffStart();
        return true;
    }
    if (EngravingItem* item = selection.element()) {
        tick = item->tick();
        staffIdx = item->staffIdx();
        return true;
    }

    selected = false;
    Measure* first = score->firstMeasure();
    if (!first) {
        return false;
    }
    staffIdx = 0;
    while (staffIdx + 1 < score->nstaves() && score->staff(staffIdx)->isDrumStaff(first->tick())) {
        ++staffIdx;
    }
    Measure* next = first;
    for (Measure* m = first; m; m = m->nextMeasure()) {
        bool notes = false;
        for (Segment* s = m->first(SegmentType::ChordRest); s && !notes; s = s->next(SegmentType::ChordRest)) {
            for (track_idx_t t = staff2track(staffIdx); t < staff2track(staffIdx) + VOICES && !notes; ++t) {
                notes = s->element(t) && s->element(t)->isChord();
            }
        }
        if (notes) {
            next = m->nextMeasure();
        }
    }
    if (!next) {
        return false;
    }
    tick = next->tick();
    return true;
}

//! a note (step >= 0) or a rest (step < 0) at tick, lasting duration; ties over the barlines
bool putNoteRest(mu::engraving::Score* score, mu::engraving::track_idx_t track, const mu::engraving::Fraction& tick,
                 const mu::engraving::Fraction& duration, int step)
{
    using namespace mu::engraving;

    Segment* segment = score->tick2segment(tick, true, SegmentType::ChordRest);
    if (!segment || segment->tick() != tick || !segment->element(track)) {
        return false;
    }

    NoteVal nval;   // a rest
    if (step >= 0) {
        Position pos;
        pos.segment = segment;
        pos.staffIdx = track2staff(track);
        pos.line = relStep(step, score->staff(pos.staffIdx)->clef(tick));
        bool error = false;
        nval = score->noteValForPosition(pos, AccidentalType::NONE, error);
        if (error) {
            return false;
        }
    }

    // not rhythmic: a quarter stays a quarter inside the beat groups of the usul (5/8 2+3), it is
    // not split into tied eighths; over a barline it is still tied
    score->setNoteRest(segment, track, nval, duration, DirectionV::AUTO, false, {}, false /*rhythmic*/);
    return true;
}

QString durationName(int ticks)
{
    using mu::engraving::Constants;
    const int q = Constants::DIVISION;
    switch (ticks) {
    case q * 4: return "1";
    case q * 3: return "2.";
    case q * 2: return "2";
    case q * 3 / 2: return "4.";
    case q: return "4";
    case q * 3 / 4: return "8.";
    case q / 2: return "8";
    case q / 4: return "16";
    default: break;
    }
    return QString("%1/16").arg(ticks / (q / 4));
}

//! "2 oktav 1 yarım ses pes"
QString tuningText(double semis)
{
    const int total = static_cast<int>(std::lround(std::abs(semis)));
    if (total == 0) {
        return QString("yazıldığı perdede");
    }
    const int octaves = total / 12;
    const int rest = total % 12;
    QStringList parts;
    if (octaves > 0) {
        parts << QString("%1 oktav").arg(octaves);
    }
    if (rest > 0) {
        parts << QString("%1 yarım ses").arg(rest);
    }
    return parts.join(" ") + (semis < 0 ? QString(" pes") : QString(" tiz"));
}

//! "Si bakiye bemol, Do diyez (Hicaz, Hicaz Uzzal, Sultaniyegâh)", "" without accidentals
QString donanimText(const std::vector<int>& komas)
{
    using namespace mu::engraving;
    static const char LETTERS[] = "CDEFGAB";
    for (const makam::Donanim& d : makam::donanimlar()) {
        std::vector<int> those(7, 0);
        for (const makam::DonanimAcc& acc : d.acc) {
            those[std::string(LETTERS).find(acc.letter)] = acc.koma;
        }
        if (those == komas) {
            return d.acc.empty() ? QString() : QString("%1 (%2)").arg(QString::fromUtf8(d.text), QString::fromUtf8(d.makamlar));
        }
    }
    static const char* NAMES[] = { "Do", "Re", "Mi", "Fa", "Sol", "La", "Si" };
    QStringList parts;
    for (int d = 0; d < 7 && d < static_cast<int>(komas.size()); ++d) {
        QString accidental;
        switch (komas[d]) {
        case 0: continue;
        case -1: accidental = "koma bemol";
            break;
        case -4: accidental = "bakiye bemol";
            break;
        case -5: accidental = "bemol";
            break;
        case -8: accidental = "büyük mücennep bemol";
            break;
        case 1: accidental = "koma diyez";
            break;
        case 4: accidental = "diyez";
            break;
        case 5: accidental = "küçük mücennep diyez";
            break;
        case 8: accidental = "büyük mücennep diyez";
            break;
        default: accidental = QString("%1 koma").arg(komas[d]);
            break;
        }
        parts << QString("%1 %2").arg(NAMES[d], accidental);
    }
    return parts.join(", ");
}

QString tempPath(const QString& name)
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)).filePath(name);
}

QString speechDir()
{
#ifdef Q_OS_MAC
    return QDir(QCoreApplication::applicationDirPath()).filePath("../Resources/bona");
#else
    return QDir(QCoreApplication::applicationDirPath()).filePath("bona");
#endif
}
}

BonaModel::BonaModel(QObject* parent)
    : QObject(parent), muse::Contextable(muse::iocCtxForQmlObject(this))
{
    m_timer.setInterval(50);
    connect(&m_timer, &QTimer::timeout, this, &BonaModel::onTimer);
    m_progressTimer.setInterval(250);
    connect(&m_progressTimer, &QTimer::timeout, this, &BonaModel::onSpeechProgress);
    m_writeTimer.setInterval(WRITE_STEP_MS);
    connect(&m_writeTimer, &QTimer::timeout, this, &BonaModel::writeNextMeasures);
    m_passageTimer.setInterval(PASSAGE_CHECK_MS);
    connect(&m_passageTimer, &QTimer::timeout, this, &BonaModel::updatePassage);
}

BonaModel::~BonaModel()
{
    close();
}

void BonaModel::close()
{
    m_timer.stop();
    m_progressTimer.stop();
    m_passageTimer.stop();
    if (m_state == "writing") {
        // closed while writing: the rest at once
        m_writeTimer.stop();
        writePlan(m_plan.measures);
        setState("idle");
    }
    if (m_speechProcess) {
        m_speechProcess->disconnect(this);
        m_speechProcess->kill();
        m_speechProcess->waitForFinished(2000);
        m_speechProcess.reset();
    }
    if (m_state == "transcribing") {
        setState("idle");
    }
    if (m_state == "teaching") {
        m_mic.endRecording();
        setState("idle");
    } else if (m_state != "idle") {
        m_mic.endRecording();
        setState("idle");
        stopPlaybackAndRestore();
    }
    m_mic.close();
}

void BonaModel::load()
{
    const muse::Val grid = muse::settings()->value(BONA_GRID_KEY);
    if (!grid.isNull() && (grid.toInt() == 8 || grid.toInt() == 16)) {
        m_grid = grid.toInt();
    }
    const muse::Val latency = muse::settings()->value(BONA_LATENCY_KEY);
    if (!latency.isNull()) {
        m_latencyMs = std::clamp(latency.toInt(), -500, 500);
    }
    const muse::Val tempo = muse::settings()->value(BONA_TEMPO_KEY);
    if (!tempo.isNull()) {
        m_tempo = std::clamp(tempo.toInt(), MIN_TEMPO, MAX_TEMPO);
    }
    const muse::Val syllables = muse::settings()->value(BONA_SYLLABLES_KEY);
    if (!syllables.isNull() && !bona::parseModel(syllables.toString(), m_syllables)) {
        m_syllables = bona::SyllableModel();
    }

    // The speech recognition package
    const QDir dir(speechDir());
#ifdef Q_OS_WIN
    const QString program = dir.filePath("whisper-cli.exe");
#else
    const QString program = dir.filePath("whisper-cli");
#endif
    QString model;
    for (const char* name : { "ggml-small.bin", "ggml-base.bin", "ggml-medium.bin" }) {
        if (dir.exists(name)) {
            model = dir.filePath(name);
            break;
        }
    }
    if (model.isEmpty()) {
        const QStringList others = dir.entryList({ "ggml-*.bin" }, QDir::Files, QDir::Name);
        if (!others.isEmpty()) {
            model = dir.filePath(others.first());
        }
    }
    m_speechAvailable = QFileInfo::exists(program) && !model.isEmpty();
    m_speechProgram = program;
    m_speechModel = model;
    QFile versionFile(dir.filePath(SPEECH_VERSION_FILE));
    m_speechVersion = versionFile.open(QIODevice::ReadOnly) ? QString::fromUtf8(versionFile.readAll()).trimmed() : QString("0");
    checkSpeechUpdate();

    updatePassage();
    m_passageTimer.start();

    emit gridChanged();
    emit latencyMsChanged();
    emit tempoChanged();
    emit taughtChanged();
    emit speechAvailableChanged();

    std::string error;
    if (m_mic.open(error)) {
        emit micNameChanged();
        setStatusText(m_syllables.empty() && !m_speechAvailable
                      ? QString("Önce Heceleri öğret'e basıp heceleri bir kez söyleyin; öğretmeden yalnız ritim yazılır (notalar La).")
                      : QString("Kaydet'e basın (seçili ölçüden, seçim yoksa sıradaki boş ölçüden yazılır). "
                                "Bir ölçü sayılır, sonra metronomla birlikte okuyun. Ya da bir ses dosyası yükleyin."));
    } else {
        setStatusText(QString::fromStdString(error) + " Ses dosyası yükleyebilirsiniz.");
    }

    playbackController()->currentPlaybackPositionChanged().onReceive(this, [this](muse::audio::secs_t pos, muse::midi::tick_t tick) {
        onPlaybackPosition(pos.to_double(), static_cast<int>(tick));
    });
    playbackController()->isPlayingChanged().onNotify(this, [this]() {
        // the playback stopped by itself (end of the score) or from the main window
        if (m_state == "recording" && !playbackController()->isPlaying()) {
            finish();
        }
    });

    m_timer.start();
}

QString BonaModel::state() const
{
    return m_state;
}

double BonaModel::level() const
{
    return m_level;
}

QString BonaModel::micName() const
{
    return QString::fromStdString(m_mic.deviceName());
}

QString BonaModel::statusText() const
{
    return m_statusText;
}

QString BonaModel::countText() const
{
    return m_countText;
}

QString BonaModel::resultText() const
{
    return m_resultText;
}

int BonaModel::grid() const
{
    return m_grid;
}

int BonaModel::latencyMs() const
{
    return m_latencyMs;
}

bool BonaModel::canReanalyze() const
{
    return m_state == "idle" && !m_samples.empty() && (m_fromFile || !m_offsets.empty());
}

bool BonaModel::speechAvailable() const
{
    return m_speechAvailable;
}

QString BonaModel::namesText() const
{
    return m_namesText;
}

void BonaModel::setNamesText(const QString& text)
{
    if (m_namesText != text) {
        m_namesText = text;
        emit namesTextChanged();
    }
}

int BonaModel::tempo() const
{
    return m_tempo;
}

bool BonaModel::canUndo() const
{
    return m_canUndo;
}

bool BonaModel::taught() const
{
    return !m_syllables.empty();
}

void BonaModel::setTempo(int tempo)
{
    tempo = std::clamp(tempo, MIN_TEMPO, MAX_TEMPO);
    if (m_tempo != tempo) {
        m_tempo = tempo;
        muse::settings()->setSharedValue(BONA_TEMPO_KEY, muse::Val(tempo));
        emit tempoChanged();
    }
}

void BonaModel::setGrid(int grid)
{
    if (grid != 8 && grid != 16) {
        return;
    }
    if (m_grid != grid) {
        m_grid = grid;
        muse::settings()->setSharedValue(BONA_GRID_KEY, muse::Val(grid));
        emit gridChanged();
    }
}

void BonaModel::setLatencyMs(int ms)
{
    ms = std::clamp(ms, -500, 500);
    if (m_latencyMs != ms) {
        m_latencyMs = ms;
        muse::settings()->setSharedValue(BONA_LATENCY_KEY, muse::Val(ms));
        emit latencyMsChanged();
    }
}

void BonaModel::toggleRecording()
{
    if (m_state == "idle") {
        start();
    } else if (m_state == "countin" || m_state == "recording") {
        finish();
    }
}

void BonaModel::applyNames()
{
    if (!canReanalyze()) {
        return;
    }
    m_names = bona::namesFromText(m_namesText.toStdString());
    if (m_names.empty()) {
        setStatusText("Kutuda hece adı yok (do re mi fa sol la si). Adları boşlukla ayırarak yazın.");
        return;
    }
    setNamesText(QString::fromStdString(bona::namesToText(m_names)));
    undoLastWrite();   // in its place, not on top of it
    analyzeAndWrite();
}

void BonaModel::downloadSpeech()
{
    interactive()->openUrl(QUrl(m_speechReleaseUrl.isEmpty() ? QString::fromUtf8(SPEECH_DOWNLOAD_PAGE) : m_speechReleaseUrl));
}

QString BonaModel::speechUpdateText() const
{
    return m_speechUpdateText;
}

void BonaModel::checkSpeechUpdate()
{
    // each time the window opens (the user: "solfej butonu yeni güncellemeleri tarasın"); without a
    // connection nothing is said
    auto* manager = new QNetworkAccessManager(this);
    QNetworkRequest request{ QUrl(QString::fromUtf8(SPEECH_RELEASES_API)) };
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("TurkScore"));
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setTransferTimeout(SPEECH_UPDATE_TIMEOUT_MS);
    QNetworkReply* reply = manager->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, manager, reply]() {
        reply->deleteLater();
        manager->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            return;
        }
        QString newest;
        QString url;
        const QJsonArray releases = QJsonDocument::fromJson(reply->readAll()).array();
        for (const QJsonValue& value : releases) {
            const QJsonObject release = value.toObject();
            const QString tag = release.value("tag_name").toString();
            if (!tag.startsWith(QString::fromUtf8(SPEECH_TAG_PREFIX)) || release.value("draft").toBool()
                || release.value("prerelease").toBool()) {
                continue;
            }
            const QString version = tag.mid(static_cast<int>(std::strlen(SPEECH_TAG_PREFIX)));
            const QString page = release.value("html_url").toString();
            if ((newest.isEmpty() || isNewerVersion(version, newest)) && page.startsWith("https://github.com/")) {
                newest = version;
                url = page;
            }
        }
        if (newest.isEmpty()) {
            return;
        }
        m_speechReleaseUrl = url;
        const QString text = m_speechAvailable && isNewerVersion(newest, m_speechVersion)
                             ? QString("Konuşma tanıma paketinin yeni sürümü var: %1 (kurulu: %2). İndirip zip'i TurkScore zip'ini "
                                       "çıkardığınız yere çıkarın, TurkScore'u yeniden başlatın.")
                             .arg(newest, m_speechVersion)
                             : QString();
        if (text != m_speechUpdateText) {
            m_speechUpdateText = text;
            emit speechUpdateChanged();
        }
    });
}

bool BonaModel::selectPassage(QString& error)
{
    using namespace mu::engraving;

    INotationPtr notation = globalContext()->currentNotation();
    Score* score = notation ? notation->elements()->msScore() : nullptr;
    if (!score) {
        error = "Açık bir eser yok.";
        return false;
    }

    Fraction tick;
    staff_idx_t staffIdx = 0;
    bool selected = true;
    if (!passageStart(score, tick, staffIdx, selected)) {
        error = "Boş ölçü kalmadı. Ölçü ekleyin ya da yazmaya başlanacak ölçüyü seçin.";
        return false;
    }
    Measure* measure = score->tick2measure(tick);
    Staff* staff = score->staff(staffIdx);
    if (!measure || !staff) {
        error = "Seçimin ölçüsü bulunamadı.";
        return false;
    }
    if (staff->isDrumStaff(measure->tick())) {
        error = "Usul dizeğine nota yazılmaz. Çalgı dizeğinde bir ölçü seçin.";
        return false;
    }

    m_startTick = measure->tick().ticks();
    m_staffIdx = staffIdx;
    m_writtenEndTick = m_startTick;
    m_hasWritten = false;
    updateCanUndo();
    return true;
}

void BonaModel::loadFile()
{
    if (m_state != "idle") {
        return;
    }
    QString error;
    if (!selectPassage(error)) {
        setStatusText(error);
        return;
    }

    const std::vector<std::string> filter = {
        "Ses dosyaları (*.wav *.mp3 *.flac *.m4a *.aac *.mp4 *.wma)",
        "Bütün dosyalar (*)",
    };
    const muse::io::path_t path = interactive()->selectOpeningFileSync("Solfej: ses dosyası yükle", "", filter);
    if (path.empty()) {
        return;
    }

    std::vector<float> samples;
    std::string message;
    if (!bona::decodeAudioFile(path.toStdString(), bona::MicRecorder::SAMPLE_RATE, samples, message)) {
        setStatusText(QString::fromStdString(message));
        return;
    }

    m_samples = std::move(samples);
    m_offsets.clear();
    m_fromFile = true;
    m_fileName = QFileInfo(path.toQString()).fileName();
    m_names.clear();
    setNamesText(QString());
    m_resultText.clear();
    emit resultTextChanged();
    transcribeOrAnalyze();
}

void BonaModel::transcribeOrAnalyze()
{
    if (!m_speechAvailable) {
        analyzeAndWrite();
        return;
    }

    const QString wav = tempPath("makam-bona-konusma.wav");
    const QString textBase = tempPath("makam-bona-konusma");
    QFile::remove(textBase + ".txt");
    if (!bona::writeWav(wav.toStdString(), m_samples, bona::MicRecorder::SAMPLE_RATE)) {
        analyzeAndWrite();
        return;
    }

    m_speechProcess = std::make_unique<QProcess>();
    m_speechProcess->setWorkingDirectory(speechDir());
    const int threads = std::clamp(QThread::idealThreadCount(), 1, 8);
    const QStringList args = {
        "-m", m_speechModel, "-l", "tr", "-f", wav,
        "--prompt", QString::fromUtf8(SPEECH_PROMPT),
        "-t", QString::number(threads),
        // not -nt: without timestamps Whisper leaves out most of a long recording (52 s: 11 of 98 names)
        // -sns: without it a sung recording may come back as "(şarkı söylüyor)" (Kayıt (5))
        "-sns", "-np", "-pp", "-otxt", "-of", textBase,
    };
    m_speechOut.clear();
    m_heardSoFar.clear();
    m_reportedPercent = 0;
    setProgress(0.0);
    connect(m_speechProcess.get(), &QProcess::readyReadStandardOutput, this, [this]() { onSpeechOutput(); });
    connect(m_speechProcess.get(), &QProcess::readyReadStandardError, this, [this]() { onSpeechOutput(); });
    connect(m_speechProcess.get(), &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus status) {
        onTranscribed(status == QProcess::NormalExit && exitCode == 0);
    });
    connect(m_speechProcess.get(), &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            onTranscribed(false);
        }
    });
    QTimer::singleShot(SPEECH_TIMEOUT_MS, m_speechProcess.get(), [this]() {
        if (m_speechProcess) {
            m_speechProcess->kill();
        }
    });

    setState("transcribing");
    setCountText("");
    setStatusText("Heceler dinleniyor (konuşma tanıma)… Hepsi dinlenince ölçülere ikişer ikişer yazılır.");
    m_speechClock.start();
    m_progressTimer.start();
    m_speechProcess->start(m_speechProgram, args);
}

QString BonaModel::passageText() const
{
    return m_passageText;
}

QString BonaModel::adviceText() const
{
    return m_adviceText;
}

void BonaModel::updatePassage()
{
    using namespace mu::engraving;

    // where the writing would start: the selection, else the next empty measure (passageStart)
    QString passage;
    QStringList advice;
    INotationPtr notation = globalContext()->currentNotation();
    Score* score = notation ? notation->elements()->msScore() : nullptr;
    Fraction tick;
    staff_idx_t staffIdx = 0;
    bool selected = true;
    if (score && !passageStart(score, tick, staffIdx, selected)) {
        passage = "Boş ölçü kalmadı: ölçü ekleyin ya da bir ölçü seçin.";
    } else if (score) {
        Measure* measure = score->tick2measure(tick);
        Staff* staff = score->staff(staffIdx);
        if (measure && staff) {
            // the usul
            QString usul;
            const TimeSig* timeSig = staff->timeSig(measure->tick());
            const Fraction sig = measure->timesig();
            if (timeSig) {
                if (const std::optional<makam::Usul> u = makam::usulOfGroups(timeSig->groups(), timeSig->sig())) {
                    usul = QString("%1 (%2/%3)").arg(QString::fromStdString(u->name)).arg(sig.numerator()).arg(sig.denominator());
                }
            }
            if (usul.isEmpty()) {
                usul = QString("%1/%2").arg(sig.numerator()).arg(sig.denominator());
                if (sig == Fraction(4, 4)) {
                    advice << "Usul seçilmemiş görünüyor (4/4). Okuyacağınız usulü seçin: ritim ölçülere ona göre yerleşir.";
                }
            }

            // the donanım
            std::vector<int> komas = makam::keySigKomas(staff->keySigEvent(measure->tick()));
            komas.resize(7, 0);
            const QString donanim = donanimText(komas);
            if (donanim.isEmpty()) {
                advice << "Donanım seçilmemiş. Makamın donanımını seçin (Hicaz: Si bakiye bemol, Do diyez): "
                          "perdeler ona göre okunur, notalar arızasız yazılır.";
            }

            // a transposing instrument: the donanım and the notes are written transposed
            const Interval transposition = staff->part() ? staff->part()->instrument(measure->tick())->transpose() : Interval();
            if (transposition.chromatic != 0 && !score->style().styleB(Sid::concertPitch)) {
                advice << "Bu dizeğin çalgısı aktarımlı: donanım ve notalar aktarılarak yazılır. "
                          "Konser perdesini açın ya da aktarımsız bir çalgı seçin.";
            }

            passage = QString("%1%2. ölçü · Usul: %3 · Donanım: %4")
                      .arg(selected ? QString() : QString("Seçim yok, sıradaki boş ölçü: "))
                      .arg(measure->no() + 1)
                      .arg(usul, donanim.isEmpty() ? QString("yok") : donanim);
        }
    }
    const QString adviceText = advice.join("\n");
    if (passage != m_passageText || adviceText != m_adviceText) {
        m_passageText = passage;
        m_adviceText = adviceText;
        emit passageChanged();
    }
}

double BonaModel::progress() const
{
    return m_progress;
}

void BonaModel::setProgress(double progress)
{
    if (m_progress != progress) {
        m_progress = progress;
        emit progressChanged();
    }
}

void BonaModel::onSpeechProgress()
{
    // whisper-cli tells its progress only at the end of each 30 s window: between them the time
    // it took before per second of sound
    const double soundSecs = double(m_samples.size()) / bona::MicRecorder::SAMPLE_RATE;
    const double expected = std::max(1.0, soundSecs * m_speechSecsPerSec);
    const double byTime = std::min(0.95, m_speechClock.elapsed() / 1000.0 / expected);
    setProgress(std::max(m_progress, std::max(byTime, 0.95 * m_reportedPercent / 100.0)));
}

void BonaModel::onSpeechOutput()
{
    if (!m_speechProcess) {
        return;
    }
    // "whisper_print_progress_callback: progress =  54%"
    const QString err = QString::fromUtf8(m_speechProcess->readAllStandardError());
    static const QRegularExpression progressLine("progress\\s*=\\s*(\\d+)%");
    for (auto it = progressLine.globalMatch(err); it.hasNext();) {
        m_reportedPercent = std::max(m_reportedPercent, it.next().captured(1).toInt());
    }

    // "[00:00:00.000 --> 00:00:29.000]   do re mi …": a window recognized, its names shown (the
    // notes are written when all of it is heard: the user wants it so, 2026-12-05)
    m_speechOut += m_speechProcess->readAllStandardOutput();
    static const QRegularExpression segmentLine("^\\[(\\d+):(\\d+):([\\d.]+) --> (\\d+):(\\d+):([\\d.]+)\\]\\s*(.*)$");
    int newline;
    bool heardMore = false;
    while ((newline = m_speechOut.indexOf('\n')) >= 0) {
        const QString line = QString::fromUtf8(m_speechOut.left(newline)).trimmed();
        m_speechOut.remove(0, newline + 1);
        const QRegularExpressionMatch match = segmentLine.match(line);
        if (match.hasMatch()) {
            m_heardSoFar += " " + match.captured(7);
            heardMore = true;
        }
    }
    if (heardMore) {
        setNamesText(QString::fromStdString(bona::namesToText(bona::namesFromText(m_heardSoFar.toStdString()))));
    }
}

void BonaModel::onTranscribed(bool ok)
{
    if (m_state != "transcribing") {
        return;
    }
    if (m_speechProcess) {
        m_speechProcess->disconnect(this);
        m_speechProcess.release()->deleteLater();
    }
    m_progressTimer.stop();
    const double soundSecs = double(m_samples.size()) / bona::MicRecorder::SAMPLE_RATE;
    if (ok && soundSecs > 5.0) {
        m_speechSecsPerSec = m_speechClock.elapsed() / 1000.0 / soundSecs;
    }
    setProgress(1.0);
    setState("idle");

    QString text;
    QFile file(tempPath("makam-bona-konusma.txt"));
    if (ok && file.open(QIODevice::ReadOnly)) {
        text = QString::fromUtf8(file.readAll());
    }
    m_names = bona::namesFromText(text.toStdString());
    setNamesText(QString::fromStdString(bona::namesToText(m_names)));
    analyzeAndWrite();
    const QString note = !ok ? QString(" (Konuşma tanıma çalışmadı; heceler sesin renginden tanındı.)")
                         : m_names.empty() ? QString(" (Konuşma tanıma hece adı duymadı; heceler sesin renginden tanındı.)")
                         : QString();
    if (m_state == "writing") {
        m_plan.doneText += note;   // shown when all of it is written
    } else {
        setStatusText(m_statusText + note);
    }
}

void BonaModel::reanalyze()
{
    if (canReanalyze()) {
        undoLastWrite();   // in its place, not on top of it
        analyzeAndWrite();
    }
}

void BonaModel::undo()
{
    if (undoLastWrite()) {
        setStatusText("Solfej'in son yazdığı geri alındı. Yeniden kaydedebilirsiniz.");
        m_resultText.clear();
        emit resultTextChanged();
    }
}

bool BonaModel::canUndoWrite() const
{
    if (!m_hasWritten) {
        return false;
    }
    INotationPtr notation = globalContext()->currentNotation();
    INotationUndoStackPtr undoStack = notation ? notation->undoStack() : nullptr;
    return undoStack && notation.get() == m_writtenNotation && undoStack->canUndo()
           && undoStack->currentStateIndex() == m_writtenUndoIndex;
}

bool BonaModel::undoLastWrite()
{
    if (!canUndoWrite()) {
        return false;
    }
    dispatcher()->dispatch("undo");
    m_hasWritten = false;
    m_writtenEndTick = m_startTick;
    updateCanUndo();
    return true;
}

void BonaModel::updateCanUndo()
{
    const bool can = m_state == "idle" && canUndoWrite();
    if (m_canUndo != can) {
        m_canUndo = can;
        emit canUndoChanged();
    }
}

void BonaModel::toggleTeaching()
{
    if (m_state == "teaching") {
        finishTeaching();
        return;
    }
    if (m_state != "idle") {
        return;
    }
    if (!m_mic.isOpen()) {
        std::string error;
        if (!m_mic.open(error)) {
            setStatusText(QString::fromStdString(error));
            return;
        }
        emit micNameChanged();
    }
    m_mic.beginRecording();
    setState("teaching");
    setCountText("do · re · mi · fa · sol · la · si");
    setStatusText("Heceleri sırayla, her birinin arasında kısa bir sessizlikle, kayıtta okuyacağınız gibi söyleyin. "
                  "Bitince Dur'a basın.");
}

void BonaModel::finishTeaching()
{
    const std::vector<float> samples = m_mic.endRecording();
    setState("idle");
    setCountText("");

    bona::writeWav(tempPath("makam-bona-ogret.wav").toStdString(), samples, bona::MicRecorder::SAMPLE_RATE);
    const std::vector<bona::Syllable> syllables = bona::findSyllables(samples, bona::MicRecorder::SAMPLE_RATE);

    bona::SyllableModel model;
    std::string message;
    if (!bona::trainModel(syllables, model, message)) {
        setStatusText(QString::fromStdString(message));
        return;
    }
    m_syllables = model;
    muse::settings()->setSharedValue(BONA_SYLLABLES_KEY, muse::Val(bona::serializeModel(model)));
    emit taughtChanged();
    setStatusText(QString::fromStdString(message)
                  + " Şimdi yazmaya başlanacak ölçüyü seçip Kaydet'e basın. Gerekirse yeniden öğretebilirsiniz.");
}

void BonaModel::start()
{
    using namespace mu::engraving;

    INotationPtr notation = globalContext()->currentNotation();
    Score* score = notation ? notation->elements()->msScore() : nullptr;
    if (!score) {
        setStatusText("Açık bir eser yok.");
        return;
    }
    if (!m_mic.isOpen()) {
        std::string error;
        if (!m_mic.open(error)) {
            setStatusText(QString::fromStdString(error));
            return;
        }
        emit micNameChanged();
    }
    if (!playbackController()->isPlayAllowed()) {
        setStatusText("Çalma şu an kullanılamıyor (sesler yükleniyor olabilir). Biraz sonra yeniden deneyin.");
        return;
    }

    QString error;
    if (!selectPassage(error)) {
        setStatusText(error);
        return;
    }
    Measure* measure = score->tick2measure(Fraction::fromTicks(m_startTick));
    const staff_idx_t staffIdx = m_staffIdx;

    // The Bona tempo: the playback speed for the recording (the tempo of the score stays)
    if (playbackController()->isPlaying()) {
        dispatcher()->dispatch("stop");
    }
    const double scoreQuarterBpm = score->tempomap()->tempo(m_startTick).toBPM().val;
    m_savedSpeed = playbackController()->tempoMultiplier();
    m_recordSpeed = scoreQuarterBpm > 0.0 ? std::clamp(m_tempo / scoreQuarterBpm, MIN_SPEED, MAX_SPEED) : 1.0;
    m_restoreSpeed = std::abs(m_recordSpeed - m_savedSpeed) > 1e-6;
    if (m_restoreSpeed) {
        playbackController()->setTempoMultiplier(m_recordSpeed);
    }
    m_quarterSecs = scoreQuarterBpm > 0.0 ? 60.0 / (scoreQuarterBpm * m_recordSpeed) : 0.8;

    const mu::notation::Tempo tempo = globalContext()->currentMasterNotation()->playback()->multipliedTempo(m_startTick);
    m_beatSecs = tempo.valueBpm > 0 ? 60.0 / tempo.valueBpm : 0.75;

    // Metronome and count-in on for the recording, as they were afterwards
    m_restoreMetronome = !playbackController()->actionChecked("metronome");
    if (m_restoreMetronome) {
        dispatcher()->dispatch("metronome");
    }
    m_restoreCountIn = !playbackController()->actionChecked("countin");
    if (m_restoreCountIn) {
        dispatcher()->dispatch("countin");
    }

    // Play from the start of the measure
    Segment* first = measure->first(SegmentType::ChordRest);
    EngravingItem* seekTo = first ? first->element(staff2track(staffIdx)) : nullptr;
    playbackController()->seekElement(seekTo ? seekTo : static_cast<EngravingItem*>(measure));

    m_offsets.clear();
    m_samples.clear();
    m_firstPosition = -1.0;
    m_mic.beginRecording();
    m_timer.start();

    setState("countin");
    setCountText("");
    setStatusText(QString("Sayım… %1. ölçüden yazılacak. Bitirmek için Dur'a basın.").arg(measure->no() + 1));
    m_countClock.start();

    dispatcher()->dispatch("play");
}

void BonaModel::onPlaybackPosition(double pos, int tick)
{
    if (m_state != "countin" && m_state != "recording") {
        return;
    }

    // During the count-in the position does not move; the first move starts the passage
    if (m_firstPosition < 0.0) {
        m_firstPosition = pos;
        return;
    }
    if (pos <= m_firstPosition + 0.0005) {
        return;
    }

    m_offsets.push_back(m_mic.nowSecs() - pos);

    if (m_state == "countin") {
        setState("recording");
    }

    const MeasureBeat beat = globalContext()->currentMasterNotation()->playback()->beat(tick);
    setCountText(QString("%1. ölçü · %2").arg(beat.measureIndex + 1).arg(static_cast<int>(beat.beat) + 1));
}

void BonaModel::onTimer()
{
    const double level = m_mic.isOpen() ? std::min(1.0, static_cast<double>(m_mic.level()) * 1.5) : 0.0;
    if (std::abs(level - m_level) > 0.005) {
        m_level = level;
        emit levelChanged();
    }

    updateCanUndo();

    if (m_state == "countin" && m_beatSecs > 0.0) {
        const int count = static_cast<int>(m_countClock.elapsed() / 1000.0 / m_beatSecs) + 1;
        setCountText(QString::number(count));
    }
}

void BonaModel::finish()
{
    if (m_state == "idle") {
        return;
    }

    m_samples = m_mic.endRecording();
    m_recordingStartSecs = m_mic.recordingStartSecs();
    setState("idle");   // before stopping: the stop notifies isPlayingChanged
    setCountText("");
    stopPlaybackAndRestore();

    if (m_offsets.empty()) {
        m_samples.clear();
        setStatusText("Çalma başlamadan kayıt durdu; bir şey yazılmadı.");
        m_resultText.clear();
        emit resultTextChanged();
        return;
    }

    m_writtenEndTick = m_startTick;
    m_fromFile = false;
    m_fileName.clear();
    m_names.clear();
    setNamesText(QString());
    transcribeOrAnalyze();
}

void BonaModel::stopPlaybackAndRestore()
{
    if (playbackController()->isPlaying()) {
        dispatcher()->dispatch("stop");
    }
    if (m_restoreMetronome) {
        dispatcher()->dispatch("metronome");
        m_restoreMetronome = false;
    }
    if (m_restoreCountIn) {
        dispatcher()->dispatch("countin");
        m_restoreCountIn = false;
    }
    if (m_restoreSpeed) {
        playbackController()->setTempoMultiplier(m_savedSpeed);
        m_restoreSpeed = false;
    }
}

void BonaModel::analyzeAndWrite()
{
    using namespace mu::engraving;

    INotationPtr notation = globalContext()->currentNotation();
    IMasterNotationPtr master = globalContext()->currentMasterNotation();
    Score* score = notation ? notation->elements()->msScore() : nullptr;
    if (!score || !master) {
        setStatusText("Açık bir eser yok.");
        return;
    }

    // The names heard by the speech recognition give the number of syllables
    const bool heard = !m_names.empty();

    // The donanım and the staff, for the solfège (sung on the pitches)
    const Staff* staff = score->staff(m_staffIdx);
    const Fraction startTick = Fraction::fromTicks(m_startTick);
    std::vector<int> keyKomas = staff ? makam::keySigKomas(staff->keySigEvent(startTick)) : std::vector<int>();
    keyKomas.resize(7, 0);
    const int middleStep = staff ? absStep(MIDDLE_LINE, staff->clef(startTick)) : LA_STEP;
    bona::SolfegeReading reading;

    bona::AnalysisInfo info;
    std::vector<bona::Syllable> syllables;
    std::vector<bona::TimedSpan> spans;
    std::vector<bona::QuantizedNote> notes;
    int gridTicks = 0;
    double minSpacing = FILE_MIN_SPACING_SECS;
    double offset = 0.0;
    double currentSpeed = 1.0;
    double shift = 0.0;
    double agreement = 0.0;
    int shiftMs = 0;
    double unitSecs = 0.0;
    int unitValue = 0;
    bona::Meter meter;

    // The names of the syllables: heard, or by sound colour
    std::vector<std::string> names;
    auto findNames = [&]() {
        names.clear();
        // heard: those sung (a name the speech recognition heard twice is left out)
        const std::vector<std::string>& heardNames = reading.names.size() == syllables.size() ? reading.names : m_names;
        for (size_t i = 0; i < syllables.size(); ++i) {
            names.push_back(heard && i < heardNames.size() ? heardNames[i] : bona::recognize(syllables[i], m_syllables));
        }
    };

    const std::vector<float>& samples = m_samples;

    if (m_fromFile) {
        // No click: the unit (the smallest note) from the onsets
        syllables = bona::syllablesOfNames(samples, bona::MicRecorder::SAMPLE_RATE, &info, minSpacing, m_names,
                                           keyKomas, middleStep, &reading);
        findNames();
        unitSecs = bona::estimateUnitSecs(syllables);
        // the counts ("la ki", "sol ki üç") are eighths: the unit is what they make it; without
        // counts the value that gives a usual tempo
        const int fromCounts = bona::countNoteValue(syllables, names, unitSecs);
        unitValue = fromCounts > 0 ? fromCounts : bona::unitNoteValue(unitSecs);

        // In the measure of the start: the place of each onset and a slowly moving tempo chosen
        // together, on a grid of at least half the beat and at least 16ths (Kayıt (5) in 4/4 on
        // 8ths: "si16 la16" written si8 la8, the measure pushed on)
        const Measure* measure = score->tick2measure(startTick);
        const Fraction timesig = measure ? measure->timesig() : Fraction(4, 4);
        const int denominator = std::max(1, timesig.denominator());
        // on 32nds: the values of 16ths and the dotted 16th with its 32nd (fa16. mi32)
        const int gridValue = 2 * std::clamp(std::max({ unitValue, 2 * denominator, MIN_GRID_VALUE }), 4, 64);
        meter.fine = true;
        gridTicks = Constants::DIVISION * 4 / gridValue;
        meter.measureUnits = timesig.ticks() / gridTicks;
        meter.unitsPerBeat = std::max(1, Constants::DIVISION * 4 / denominator / gridTicks);
        meter.startPlace = measure ? (startTick - measure->tick()).ticks() / gridTicks : 0;
        meter.restUnits = std::max(1, Constants::DIVISION / 2 / gridTicks);
        notes = bona::quantizeInMeasure(syllables, unitSecs * unitValue / gridValue, gridTicks, meter, true, names);
    } else {
        // Microphone time -> playback time: the median of the offsets
        std::vector<double> offsets = m_offsets;
        std::nth_element(offsets.begin(), offsets.begin() + offsets.size() / 2, offsets.end());
        offset = offsets[offsets.size() / 2];
        const double latency = m_latencyMs / 1000.0;

        // Two syllables of one breath are at least 60% of a grid unit apart
        const double gridSecs = m_quarterSecs * 4.0 / m_grid;
        minSpacing = std::clamp(0.6 * gridSecs, 0.10, 0.25);

        syllables = bona::syllablesOfNames(samples, bona::MicRecorder::SAMPLE_RATE, &info, minSpacing, m_names,
                                           keyKomas, middleStep, &reading);

        // The recording was played at the Bona speed; the time map of the score now has the speed
        // set afterwards
        INotationPlaybackPtr playback = master->playback();
        currentSpeed = playbackController()->tempoMultiplier();
        const double speedScale = currentSpeed > 0.0 ? m_recordSpeed / currentSpeed : 1.0;

        // Before the start of the score (a syllable sung a little early on the first beat of the
        // first measure) the time goes on at the tempo of the start
        const double ticksPerSec = (static_cast<double>(playback->secToTick(0.5)) - playback->secToTick(0.0)) / 0.5;

        auto toTicks = [&](double micSecs) {
            const double playSecs = (micSecs - offset - latency) * speedScale;
            const double tick = playSecs >= 0.0
                                ? static_cast<double>(playback->secToTick(playSecs))
                                : static_cast<double>(playback->secToTick(0.0)) + playSecs * ticksPerSec;
            return tick - m_startTick;
        };
        for (const bona::Syllable& s : syllables) {
            spans.push_back({ toTicks(m_recordingStartSecs + s.onset), toTicks(m_recordingStartSecs + s.end) });
        }

        // The singer's steady lateness or earliness against the click is taken off
        gridTicks = Constants::DIVISION * 4 / m_grid;
        shift = bona::alignmentOffset(spans, gridTicks, &agreement);
        for (bona::TimedSpan& span : spans) {
            span.onset -= shift;
            span.end -= shift;
        }
        shiftMs = static_cast<int>(std::lround(shift / gridTicks * gridSecs * 1000.0));

        notes = bona::quantize(spans, gridTicks);
    }

    findNames();

    // "ki", "üç": the note before goes on
    notes = bona::joinHolds(notes, names);

    // The analysis, for checking afterwards
    {
        bona::writeWav(tempPath("makam-bona-son.wav").toStdString(), m_samples, bona::MicRecorder::SAMPLE_RATE);
        QFile file(tempPath("makam-bona-son.txt"));
        if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QTextStream out(&file);
            out << "ses (dB): sessizlik " << info.noiseDb << ", en yüksek " << info.peakDb << ", eşik " << info.thresholdDb << "\n";
            out << "duyulan adlar (" << m_names.size() << "): " << m_namesText << "\n";
            if (m_fromFile) {
                out << "dosya: " << m_fileName << ", birim sn: " << unitSecs << " (" << unitValue << "'lik), ölçü "
                    << meter.measureUnits << " birim, vuruş " << meter.unitsPerBeat << ", başlangıç " << meter.startPlace << "\n";
            } else {
                out << "mikrofon: " << micName() << "\n";
                out << "kayit basi (mikrofon sn): " << m_recordingStartSecs << ", fark (medyan): " << offset
                    << ", fark sayisi: " << m_offsets.size() << ", gecikme ms: " << m_latencyMs << "\n";
                out << "hiz: kayit " << m_recordSpeed << ", simdi " << currentSpeed << ", dortluk sn: " << m_quarterSecs << "\n";
                out << "klik kaymasi: " << shift << " tick (" << shiftMs << " ms), uyum " << agreement << "\n";
            }
            out << "en az hece araligi sn: " << minSpacing << ", baslangic tick: " << m_startTick << ", birim: " << gridTicks << " tick\n";
            out << "ogretilmis hece: " << m_syllables.templates.size() << ", s/f esigi " << m_syllables.fricationThreshold << "\n";
            out << "solfej: " << (reading.sung ? "evet" : "hayir") << ", uyum " << reading.fit << ", akort (soylenen - yazilan) "
                << reading.tuningSemis << " yarim ses, donanim komalari " << keyKomas[0] << " " << keyKomas[1] << " " << keyKomas[2]
                << " " << keyKomas[3] << " " << keyKomas[4] << " " << keyKomas[5] << " " << keyKomas[6] << "\n";
            out << "heceler (kayit sn, hisirti, ad, perde midi/yayilma, yazilan basamak/koma/sapma):\n";
            for (size_t i = 0; i < syllables.size(); ++i) {
                out << "  " << syllables[i].onset << " - " << syllables[i].end;
                if (i < spans.size()) {
                    out << "  ->  " << spans[i].onset << " - " << spans[i].end;
                }
                out << "  (" << syllables[i].peakDb << " dB)  hisirti " << syllables[i].fricationFrames
                    << "  " << QString::fromStdString(names[i]) << "  perde " << syllables[i].pitch << "/" << syllables[i].pitchSpread;
                if (i < reading.pitches.size() && reading.pitches[i].step >= 0) {
                    out << "  -> " << reading.pitches[i].step << " " << reading.pitches[i].koma << " " << reading.pitches[i].offSemis;
                }
                out << "\n";
            }
            out << "notalar (tick, sure, hece):\n";
            for (const bona::QuantizedNote& n : notes) {
                out << "  " << n.tick << "  " << n.duration << "  " << n.index << "\n";
            }
        }
    }

    if (notes.empty()) {
        setStatusText(m_fromFile
                      ? QString("Dosyada okunan hece bulunamadı.")
                      : syllables.empty()
                      ? QString("Ses bulunamadı. Mikrofonun seviyesi oynuyor mu? Biraz daha yüksek sesle okuyun.")
                      : QString("Heceler ölçünün başından önce kaldı; yazılacak nota yok. Sayımdan sonra okuyun."));
        m_resultText.clear();
        emit resultTextChanged();
        return;
    }

    // The log: the donanım of the staff (the user chooses it, Bona does not write one)
    {
        Staff* writeStaff = score->staff(m_staffIdx);
        const Interval transposition = writeStaff && writeStaff->part() ? writeStaff->part()->instrument(startTick)->transpose() : Interval();
        QFile logFile(tempPath("makam-bona-son.txt"));
        if (logFile.open(QIODevice::Append | QIODevice::Text)) {
            QTextStream(&logFile) << QString("donanim: dizekte %1 %2 %3 %4 %5 %6 %7, aktarim %8 yarim ses, konser perdesi %9\n")
                .arg(keyKomas[0]).arg(keyKomas[1]).arg(keyKomas[2]).arg(keyKomas[3]).arg(keyKomas[4]).arg(keyKomas[5])
                .arg(keyKomas[6]).arg(transposition.chromatic).arg(score->style().styleB(Sid::concertPitch) ? "acik" : "kapali");
        }
    }

    QString shiftText;
    if (m_fromFile) {
        const double quarterBpm = unitSecs > 0.0 ? 60.0 / (unitSecs * unitValue / 4.0) : 0.0;
        shiftText = QString(" Kaydın temposu ♩≈%1 bulundu (en kısa nota %2'lik).").arg(std::lround(quarterBpm)).arg(unitValue);
    } else if (shiftMs >= 10) {
        shiftText = QString(" Klikten ortalama %1 ms geç okudunuz; düzeltildi.").arg(shiftMs);
    } else if (shiftMs <= -10) {
        shiftText = QString(" Klikten ortalama %1 ms erken okudunuz; düzeltildi.").arg(-shiftMs);
    }
    QString pitchText = heard
                        ? QString(" Yanlış duyulan heceyi kutuda düzeltip Bu hecelerle yaz'a basabilirsiniz.")
                        : (m_syllables.empty() && !reading.sung ? QString(" Heceler öğretilmediği için notalar La yazıldı.") : QString());
    if (reading.sung) {
        pitchText = QString(" Perdeli solfej olarak okundu (sesiniz yazılandan %1); oktav ve arızalar sesten alındı.")
                    .arg(tuningText(reading.tuningSemis)) + pitchText;
    }
    // Written two measures at a time (all of the analysis is ready: the screen follows it)
    m_plan = WritePlan();
    m_plan.notes = notes;
    m_plan.names = names;
    m_plan.reading = reading;
    m_plan.keyKomas = keyKomas;
    m_plan.doneText = shiftText + pitchText;
    {
        const Measure* first = score->tick2measure(startTick);
        const Fraction lastTick = startTick + Fraction::fromTicks(notes.back().tick + notes.back().duration - 1);
        const Measure* last = score->tick2measure(lastTick);
        m_plan.measures = first && last ? last->no() - first->no() + 1 : 1;
    }
    m_planMeasures = 0;
    setState("writing");
    writeNextMeasures();
    if (m_state == "writing") {
        m_writeTimer.start();
    }
}

void BonaModel::writeNextMeasures()
{
    if (m_state != "writing") {
        m_writeTimer.stop();
        return;
    }
    m_planMeasures = std::min(m_plan.measures, m_planMeasures + WRITE_STEP_MEASURES);
    writePlan(m_planMeasures);
    if (m_planMeasures >= m_plan.measures) {
        m_writeTimer.stop();
        setState("idle");
        updateCanUndo();
    }
}

void BonaModel::writePlan(int measures)
{
    using namespace mu::engraving;

    INotationPtr notation = globalContext()->currentNotation();
    Score* score = notation ? notation->elements()->msScore() : nullptr;
    if (!score || m_plan.notes.empty()) {
        return;
    }
    // the measures written before: again, with two more
    if (m_hasWritten) {
        undoLastWrite();
    }
    const std::vector<bona::QuantizedNote>& notes = m_plan.notes;
    const std::vector<std::string>& names = m_plan.names;
    const bona::SolfegeReading& reading = m_plan.reading;
    const std::vector<int>& keyKomas = m_plan.keyKomas;

    // Writing: from the start of the measure, rests in the gaps, and what an earlier analysis of
    // the same recording wrote further is cleared
    const track_idx_t track = staff2track(m_staffIdx);
    const Fraction start = Fraction::fromTicks(m_startTick);
    Fraction cur = start;
    int written = 0;
    int previousStep = -1;
    QStringList writtenNames;
    std::map<int, int> carry;          // solfège: step -> koma of an accidental, until the end of the measure
    const Measure* carryMeasure = nullptr;

    // the end of the measures to write
    const Measure* limitMeasure = score->tick2measure(start);
    for (int m = 0; m < measures && limitMeasure; ++m) {
        limitMeasure = limitMeasure->nextMeasure();
    }
    const Fraction limit = limitMeasure ? limitMeasure->tick() : score->endTick();

    INotationUndoStackPtr undoStack = notation->undoStack();
    undoStack->prepareChanges(muse::TranslatableString("undoableAction", "Solfej"));

    for (const bona::QuantizedNote& n : notes) {
        const Fraction tick = start + Fraction::fromTicks(n.tick);
        if (tick >= limit) {
            break;
        }
        if (tick > cur) {
            if (!putNoteRest(score, track, cur, tick - cur, -1)) {
                break;
            }
            cur = tick;
        }

        // The pitch: the recognized degree on the line nearest to the note before (the first
        // one near the middle of the staff)
        const std::string& name = names[n.index];
        const int degree = bona::syllableDegree(name);
        const bool silent = bona::isRestName(name) || bona::isHoldName(name);   // "es" (a count at the start): a rest
        int step = silent ? -1 : LA_STEP;
        const bona::SungPitch* sung = reading.sung && static_cast<size_t>(n.index) < reading.pitches.size()
                                      && reading.pitches[n.index].step >= 0 && !silent
                                      ? &reading.pitches[n.index] : nullptr;
        if (sung) {
            // solfège: the octave from the voice
            step = sung->step;
            previousStep = step;
        } else if (degree >= 0) {
            const int reference = previousStep >= 0
                                  ? previousStep
                                  : absStep(MIDDLE_LINE, score->staff(m_staffIdx)->clef(cur));
            step = nearestStep(degree, reference);
            previousStep = step;
        }

        const Fraction duration = Fraction::fromTicks(n.duration);
        if (!putNoteRest(score, track, cur, duration, step)) {
            break;
        }

        // solfège: an accidental where the voice is clearly off the donanım (fa natural in Hicaz)
        QString shownName = name.empty() ? QString("?") : QString::fromStdString(name);
        if (sung) {
            const int sungDegree = ((step % 7) + 7) % 7;
            shownName = QString::fromStdString(bona::syllableNames()[sungDegree]);
            const Measure* measure = score->tick2measure(cur);
            if (measure != carryMeasure) {
                carry.clear();
                carryMeasure = measure;
            }
            const int read = carry.count(step) ? carry[step] : keyKomas[sungDegree];
            if (sung->koma != read) {
                const AccidentalType type = makam::accidentalOfKoma(sung->koma);
                ChordRest* cr = score->findCR(cur, track);
                Note* note = cr && cr->isChord() ? toChord(cr)->upNote() : nullptr;
                if (note && type != AccidentalType::NONE) {
                    // the line of a note just written is not laid out yet: changeAccidental reads
                    // the pitch from it (unset, the note jumped to the top of the range)
                    note->updateLine();
                    score->changeAccidental(note, type);
                    carry[step] = sung->koma;
                }
            }
            if (sung->koma != keyKomas[sungDegree]) {
                shownName += sung->koma == 0 ? QString("♮") : QString("(%1%2)").arg(sung->koma > 0 ? "+" : "").arg(sung->koma);
            }
        }
        cur += duration;
        ++written;
        writtenNames << shownName + QString("·") + durationName(n.duration);
    }
    const Fraction end = cur;
    if (cur.ticks() < m_writtenEndTick) {
        putNoteRest(score, track, cur, Fraction::fromTicks(m_writtenEndTick) - cur, -1);
    }
    m_writtenEndTick = end.ticks();

    // The written passage stays selected
    ChordRest* firstCr = score->findCR(start, track);
    ChordRest* lastCr = end > start ? score->findCR(end - Fraction::fromTicks(1), track) : nullptr;
    if (firstCr) {
        score->select(firstCr, SelectType::SINGLE, m_staffIdx);
        if (lastCr && lastCr != firstCr) {
            score->select(lastCr, SelectType::RANGE, m_staffIdx);
        }
    }
    undoStack->commitChanges();

    m_writtenNotation = notation.get();
    m_writtenUndoIndex = undoStack->currentStateIndex();
    m_hasWritten = written > 0;
    updateCanUndo();

    // The result: do·4  re·4  mi·8 …
    m_resultText = QString("%1 nota: %2").arg(written).arg(writtenNames.join("  "));
    emit resultTextChanged();

    const Measure* lastMeasure = score->tick2measure(end - Fraction::fromTicks(1));
    const QString measuresText = QString("%1.–%2. ölçü").arg(score->tick2measure(start)->no() + 1)
                                 .arg(lastMeasure ? lastMeasure->no() + 1 : score->tick2measure(start)->no() + 1);
    if (measures >= m_plan.measures) {
        setStatusText(QString("%1 yazıldı.%2 Yanlışsa Geri al'a basın.").arg(measuresText, m_plan.doneText));
    } else {
        setStatusText(QString("Yazılıyor… %1").arg(measuresText));
    }
}

void BonaModel::setState(const QString& state)
{
    if (m_state != state) {
        m_state = state;
        emit stateChanged();
        emit resultTextChanged();   // canReanalyze
    }
}

void BonaModel::setStatusText(const QString& text)
{
    if (m_statusText != text) {
        m_statusText = text;
        emit statusTextChanged();
    }
}

void BonaModel::setCountText(const QString& text)
{
    if (m_countText != text) {
        m_countText = text;
        emit countTextChanged();
    }
}
