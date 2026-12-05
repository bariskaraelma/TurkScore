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

#include <vector>

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <qqmlintegration.h>

#include "async/asyncable.h"
#include "modularity/ioc.h"
#include "actions/iactionsdispatcher.h"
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

    muse::ContextInject<context::IGlobalContext> globalContext = { this };
    muse::ContextInject<playback::IPlaybackController> playbackController = { this };
    muse::ContextInject<muse::actions::IActionsDispatcher> dispatcher = { this };

public:
    explicit BonaModel(QObject* parent = nullptr);
    ~BonaModel() override;

    QString state() const;   // "idle", "countin", "recording", "teaching"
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

    Q_INVOKABLE void load();
    Q_INVOKABLE void toggleRecording();
    Q_INVOKABLE void toggleTeaching();
    Q_INVOKABLE void reanalyze();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void close();   // the window closes: stop a recording, release the microphone

public slots:
    void setGrid(int grid);
    void setLatencyMs(int ms);
    void setTempo(int tempo);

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

private:
    void start();
    void finish();
    void stopPlaybackAndRestore();
    void analyzeAndWrite();
    void finishTeaching();
    bool undoLastWrite();
    void updateCanUndo();
    void onTimer();
    void onPlaybackPosition(double pos, int tick);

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

    // what Bona wrote last, for "Geri al"
    const void* m_writtenNotation = nullptr;
    size_t m_writtenUndoIndex = 0;
    bool m_hasWritten = false;

    // the recording and its time
    std::vector<float> m_samples;
    double m_recordingStartSecs = 0.0;   // microphone time of the first sample
    double m_firstPosition = -1.0;       // playback position when it started (count-in: no move)
    std::vector<double> m_offsets;       // microphone time - playback time
};
}
