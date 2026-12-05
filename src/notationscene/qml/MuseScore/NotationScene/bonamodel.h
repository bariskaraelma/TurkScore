/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Makam: model of the "Bona" window, note entry by voice. The user selects a measure, presses
 * Record and, after the count-in, sings with the metronome; on Stop the syllables are found,
 * put on the grid (8th or 16th) and written from the selected measure on, in one undo step.
 *
 * The recording is played at the Bona tempo (playback speed, ♩ = 75 by default; the score's tempo
 * stays). The time of the microphone is matched to the time of the playback by the playback
 * position updates (the median of their offsets); "Gecikme" moves the notes earlier by the
 * latency of the sound card, and the steady lateness or earliness of the singer against the
 * click is found in each recording and taken off (bona::alignmentOffset).
 *
 * Pitches: the user teaches the syllables once (do re mi fa sol la si, said one by one; kept in
 * the settings). Each syllable of a recording is recognized and written on the nearest line
 * to the note before (the first one near the middle of the staff), with the key signature.
 * Without taught syllables every note is La.
 *
 * "Geri al" undoes what Bona wrote last (when it is still the last step of the undo stack).
 *
 * Speech recognition (optional): with the separate "TurkScore Bona" package (whisper.cpp and its
 * model in the bona folder next to the program) the names are heard by Whisper; the recording
 * gives only the times of the syllables (as many as the names). The heard names are shown in a
 * text box, where they can be corrected and written again ("Bu hecelerle yaz").
 *
 * "Ses dosyası yükle": a recording without a click (wav, mp3, flac, m4a). The tempo is found from
 * the onsets (bona::estimateUnitSecs) and the notes are written from the selected measure on.
 *
 * The last recording and its analysis are kept in the temp folder (makam-bona-son.wav/.txt).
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
#pragma once

#include <memory>
#include <string>
#include <vector>

#include <QElapsedTimer>
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <qqmlintegration.h>

#include "async/asyncable.h"
#include "modularity/ioc.h"
#include "actions/iactionsdispatcher.h"
#include "iinteractive.h"
#include "context/iglobalcontext.h"
#include "playback/iplaybackcontroller.h"

#include "bonaanalysis.h"
#include "bonarecorder.h"

namespace mu::notation {
class BonaModel : public QObject, public muse::Contextable, public muse::async::Asyncable
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(double level READ level NOTIFY levelChanged)
    Q_PROPERTY(QString micName READ micName NOTIFY micNameChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(QString countText READ countText NOTIFY countTextChanged)
    Q_PROPERTY(QString resultText READ resultText NOTIFY resultTextChanged)
    Q_PROPERTY(int grid READ grid WRITE setGrid NOTIFY gridChanged)
    Q_PROPERTY(int latencyMs READ latencyMs WRITE setLatencyMs NOTIFY latencyMsChanged)
    Q_PROPERTY(bool canReanalyze READ canReanalyze NOTIFY resultTextChanged)
    Q_PROPERTY(int tempo READ tempo WRITE setTempo NOTIFY tempoChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY canUndoChanged)
    Q_PROPERTY(bool taught READ taught NOTIFY taughtChanged)
    Q_PROPERTY(bool speechAvailable READ speechAvailable NOTIFY speechAvailableChanged)
    Q_PROPERTY(QString speechUpdateText READ speechUpdateText NOTIFY speechUpdateChanged)
    Q_PROPERTY(QString namesText READ namesText WRITE setNamesText NOTIFY namesTextChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString passageText READ passageText NOTIFY passageChanged)
    Q_PROPERTY(QString adviceText READ adviceText NOTIFY passageChanged)

    muse::ContextInject<context::IGlobalContext> globalContext = { this };
    muse::ContextInject<playback::IPlaybackController> playbackController = { this };
    muse::ContextInject<muse::actions::IActionsDispatcher> dispatcher = { this };
    muse::ContextInject<muse::IInteractive> interactive = { this };

public:
    explicit BonaModel(QObject* parent = nullptr);
    ~BonaModel() override;

    QString state() const;   // "idle", "countin", "recording", "teaching", "transcribing", "writing"
    double level() const;
    QString micName() const;
    QString statusText() const;
    QString countText() const;
    QString resultText() const;
    int grid() const;        // 8 or 16
    int latencyMs() const;
    bool canReanalyze() const;
    int tempo() const;       // quarter notes per minute while recording
    bool canUndo() const;
    bool taught() const;
    bool speechAvailable() const;   // the TurkScore Bona package is installed
    QString speechUpdateText() const;   // a newer TurkScore Bona package on GitHub, if any
    QString namesText() const;      // the names heard (or corrected): "do re mi"
    double progress() const;        // of the speech recognition, 0..1
    QString passageText() const;    // the usul and the donanım where the writing starts
    QString adviceText() const;     // what to choose before (an usul, a donanım), if anything

    Q_INVOKABLE void load();
    Q_INVOKABLE void toggleRecording();
    Q_INVOKABLE void toggleTeaching();
    Q_INVOKABLE void reanalyze();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void loadFile();          // "Ses dosyası yükle"
    Q_INVOKABLE void applyNames();        // write again with the names of the text box
    Q_INVOKABLE void downloadSpeech();    // the download page of the TurkScore Bona package
    Q_INVOKABLE void close();   // the window closes: stop a recording, release the microphone

public slots:
    void setGrid(int grid);
    void setLatencyMs(int ms);
    void setTempo(int tempo);
    void setNamesText(const QString& text);

signals:
    void stateChanged();
    void levelChanged();
    void micNameChanged();
    void statusTextChanged();
    void countTextChanged();
    void resultTextChanged();
    void gridChanged();
    void latencyMsChanged();
    void tempoChanged();
    void canUndoChanged();
    void taughtChanged();
    void speechAvailableChanged();
    void speechUpdateChanged();
    void namesTextChanged();
    void progressChanged();
    void passageChanged();

private:
    void start();
    void finish();
    void stopPlaybackAndRestore();
    void analyzeAndWrite();
    void finishTeaching();
    bool undoLastWrite();
    bool canUndoWrite() const;
    void updateCanUndo();
    void setProgress(double progress);
    void writePlan(int measures);   // the notes of the first measures of the analysis
    void writeNextMeasures();       // two measures more on the screen
    void updatePassage();
    void onSpeechOutput();
    void onSpeechProgress();
    void onTimer();
    void onPlaybackPosition(double pos, int tick);
    bool selectPassage(QString& error);   // the measure and the staff of the selection
    void transcribeOrAnalyze();
    void onTranscribed(bool ok);
    void checkSpeechUpdate();   // asks GitHub for the newest "bona-<sürüm>" release

    void setState(const QString& state);
    void setStatusText(const QString& text);
    void setCountText(const QString& text);

    bona::MicRecorder m_mic;
    QTimer m_timer;
    QElapsedTimer m_countClock;

    QString m_state = "idle";
    QString m_statusText;
    QString m_countText;
    QString m_resultText;
    int m_grid = 16;
    int m_latencyMs = 190;   // measured on a laptop (Realtek, headphones)
    int m_tempo = 75;
    bool m_canUndo = false;
    bona::SyllableModel m_syllables;   // taught by the user
    bool m_speechAvailable = false;
    QString m_speechProgram;           // whisper-cli of the TurkScore Bona package
    QString m_speechModel;
    QString m_speechVersion;           // bona/surum.txt of the installed package ("0" without it)
    QString m_speechUpdateText;
    QString m_speechReleaseUrl;        // the page of the newest package release, once known
    std::unique_ptr<QProcess> m_speechProcess;
    QElapsedTimer m_speechClock;
    QTimer m_progressTimer;
    double m_progress = 0.0;
    int m_reportedPercent = 0;           // printed by whisper-cli (each 30 s window)
    double m_speechSecsPerSec = 0.7;     // how long the recognition takes per second of sound (learnt)
    QByteArray m_speechOut;              // what whisper-cli printed and was not read yet
    QString m_heardSoFar;                // the text of the windows recognized so far
    std::vector<std::string> m_names;  // heard by the speech recognition (or corrected); empty: by sound colour
    QString m_namesText;
    double m_level = 0.0;

    // the passage being recorded
    int m_startTick = 0;
    size_t m_staffIdx = 0;
    int m_writtenEndTick = 0;       // end of what was written last (cleared on a new analysis)
    double m_beatSecs = 0.75;       // for the count shown during the count-in
    double m_quarterSecs = 0.8;     // a quarter note in the recording (at the Bona tempo)
    bool m_restoreMetronome = false;
    bool m_restoreCountIn = false;
    bool m_restoreSpeed = false;
    double m_savedSpeed = 1.0;          // the playback speed before the recording
    double m_recordSpeed = 1.0;         // the playback speed of the recording (the Bona tempo)

    // the analysis being written, two measures at a time (each time all of them again, so that
    // "Geri al" is one step)
    struct WritePlan {
        std::vector<bona::QuantizedNote> notes;
        std::vector<std::string> names;
        bona::SolfegeReading reading;
        std::vector<int> keyKomas;
        QString doneText;      // the status at the end, after "1.–20. ölçü yazıldı."
        int measures = 0;      // how many measures the notes reach
    };
    WritePlan m_plan;
    int m_planMeasures = 0;   // written so far
    QTimer m_writeTimer;
    QTimer m_passageTimer;
    QString m_passageText;
    QString m_adviceText;

    // what Bona wrote last, for "Geri al"
    const void* m_writtenNotation = nullptr;
    size_t m_writtenUndoIndex = 0;
    bool m_hasWritten = false;

    // the recording and its time
    std::vector<float> m_samples;
    bool m_fromFile = false;             // a sound file: no click, no playback time
    QString m_fileName;
    double m_recordingStartSecs = 0.0;   // microphone time of the first sample
    double m_firstPosition = -1.0;       // playback position when it started (count-in: no move)
    std::vector<double> m_offsets;       // microphone time - playback time
};
}
