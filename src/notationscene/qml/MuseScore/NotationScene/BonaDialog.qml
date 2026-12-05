/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Makam: "Bona" window, note entry by voice. Select a measure, press Kaydet, sing the syllables
 * with the metronome after the count-in, press Dur: the notes are written from that measure on.
 * The syllables are taught once (Heceleri öğret); without them every note is La. "Geri al" undoes
 * what Bona wrote last. With the TurkScore Bona package the names are heard by speech
 * recognition and shown in a text box, to be corrected and written again. "Ses dosyası yükle"
 * writes a recording without a click. When all is heard the notes are written two measures at a
 * time. The window shows the usul and the donanım where the writing starts and asks for them
 * when they are missing.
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
import QtQuick
import QtQuick.Layouts

import Muse.Ui
import Muse.UiComponents
import MuseScore.NotationScene

StyledDialogView {
    id: root

    title: "Solfej: sesle nota girişi"

    contentWidth: 580
    contentHeight: content.implicitHeight
    margins: 16

    modal: false
    resizable: true

    BonaModel {
        id: bonaModel
    }

    Component.onCompleted: {
        bonaModel.load()
    }

    onClosed: {
        bonaModel.close()
    }

    readonly property bool busy: bonaModel.state !== "idle"
    readonly property bool teaching: bonaModel.state === "teaching"
    readonly property bool transcribing: bonaModel.state === "transcribing"
    readonly property bool writing: bonaModel.state === "writing"
    readonly property bool recording: root.busy && !root.teaching && !root.transcribing && !root.writing

    ColumnLayout {
        id: content
        anchors.fill: parent
        spacing: 12

        // Where the writing starts: its usul and donanım, and what to choose before (they make the
        // rhythm and the perdes clearer)
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: passageColumn.implicitHeight + 16
            radius: 4
            color: ui.theme.backgroundSecondaryColor
            border.width: bonaModel.adviceText !== "" ? 1 : 0
            border.color: ui.theme.accentColor

            ColumnLayout {
                id: passageColumn
                anchors.fill: parent
                anchors.margins: 8
                spacing: 4

                StyledTextLabel {
                    Layout.fillWidth: true
                    text: bonaModel.passageText !== "" ? bonaModel.passageText : "Açık bir eser yok."
                    font: ui.theme.bodyBoldFont
                    horizontalAlignment: Text.AlignLeft
                    wrapMode: Text.WordWrap
                }

                StyledTextLabel {
                    Layout.fillWidth: true
                    visible: bonaModel.adviceText !== ""
                    text: bonaModel.adviceText
                    horizontalAlignment: Text.AlignLeft
                    wrapMode: Text.WordWrap
                }

                StyledTextLabel {
                    Layout.fillWidth: true
                    text: bonaModel.adviceText !== ""
                          ? "Önce usulü ve donanımı eserde seçin, sonra okuyun: ritim ve perdeler daha doğru yazılır."
                          : "Usul ve donanım seçili: ritim ölçülere, perdeler donanıma göre yazılır."
                    horizontalAlignment: Text.AlignLeft
                    wrapMode: Text.WordWrap
                    opacity: 0.7
                }
            }
        }

        // Microphone and its level
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            StyledTextLabel {
                text: "Mikrofon:"
            }

            StyledTextLabel {
                Layout.fillWidth: true
                text: bonaModel.micName !== "" ? bonaModel.micName : "—"
                horizontalAlignment: Text.AlignLeft
                elide: Text.ElideRight
            }
        }

        Rectangle {
            Layout.fillWidth: true
            height: 8
            radius: 4
            color: ui.theme.buttonColor

            Rectangle {
                width: parent.width * bonaModel.level
                height: parent.height
                radius: 4
                color: bonaModel.level > 0.9 ? "#d9534f" : ui.theme.accentColor
            }
        }

        // Settings
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            StyledTextLabel {
                text: "Birim:"
            }

            StyledDropdown {
                Layout.preferredWidth: 120
                enabled: !root.busy
                model: [
                    { text: "8'lik", value: 8 },
                    { text: "16'lık", value: 16 }
                ]
                currentIndex: indexOfValue(bonaModel.grid)
                onActivated: function(index, value) {
                    bonaModel.grid = value
                }
            }

            Item {
                Layout.fillWidth: true
            }

            StyledTextLabel {
                text: "Tempo ♩ ="
            }

            IncrementalPropertyControl {
                id: tempoControl
                Layout.preferredWidth: 90
                enabled: !root.busy
                currentValue: bonaModel.tempo
                step: 5
                decimals: 0
                minValue: 30
                maxValue: 200
                onValueEdited: function(newValue) {
                    tempoControl.currentValue = newValue
                    bonaModel.tempo = newValue
                }
            }

            StyledTextLabel {
                text: "Gecikme:"
            }

            IncrementalPropertyControl {
                id: latencyControl
                Layout.preferredWidth: 110
                enabled: !root.busy
                currentValue: bonaModel.latencyMs
                step: 10
                decimals: 0
                minValue: -500
                maxValue: 500
                measureUnitsSymbol: "ms"
                onValueEdited: function(newValue) {
                    latencyControl.currentValue = newValue
                    bonaModel.latencyMs = newValue
                }
            }
        }

        // Record / Stop and the count
        RowLayout {
            Layout.fillWidth: true
            spacing: 16

            FlatButton {
                Layout.preferredWidth: 140
                Layout.preferredHeight: 48
                accentButton: true
                enabled: !root.teaching && !root.transcribing && !root.writing
                icon: root.recording ? IconCode.STOP : IconCode.MICROPHONE
                text: root.recording ? "Dur" : "Kaydet"
                orientation: Qt.Horizontal
                onClicked: {
                    bonaModel.toggleRecording()
                }
            }

            FlatButton {
                Layout.preferredHeight: 48
                enabled: !root.busy
                icon: IconCode.OPEN_FILE
                text: "Ses dosyası yükle"
                orientation: Qt.Horizontal
                onClicked: {
                    bonaModel.loadFile()
                }
            }

            FlatButton {
                Layout.preferredHeight: 48
                enabled: !root.busy && bonaModel.canUndo
                icon: IconCode.UNDO
                text: "Geri al"
                orientation: Qt.Horizontal
                onClicked: {
                    bonaModel.undo()
                }
            }

            StyledTextLabel {
                Layout.fillWidth: true
                text: bonaModel.countText
                font.pixelSize: bonaModel.state === "countin" ? 40 : 20
                font.bold: true
                horizontalAlignment: Text.AlignLeft
            }
        }

        StyledTextLabel {
            Layout.fillWidth: true
            text: bonaModel.statusText
            horizontalAlignment: Text.AlignLeft
            wrapMode: Text.WordWrap
        }

        // The speech recognition: how far it is (what it heard is written as it goes)
        ProgressBar {
            Layout.fillWidth: true
            Layout.preferredHeight: 24
            visible: root.transcribing
            from: 0
            to: 100
            value: Math.round(bonaModel.progress * 100)
            progressStatus: Math.round(bonaModel.progress * 100) + "%"
        }

        StyledTextLabel {
            Layout.fillWidth: true
            visible: bonaModel.resultText !== ""
            text: bonaModel.resultText
            font: ui.theme.bodyBoldFont
            horizontalAlignment: Text.AlignLeft
            wrapMode: Text.WordWrap
        }

        // The names heard by the speech recognition, to be corrected
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6
            visible: bonaModel.speechAvailable || bonaModel.namesText !== ""

            StyledTextLabel {
                Layout.fillWidth: true
                text: "Duyulan heceler (yanlışı düzeltebilirsiniz):"
                horizontalAlignment: Text.AlignLeft
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                TextInputField {
                    id: namesField
                    Layout.fillWidth: true
                    enabled: !root.busy
                    currentText: bonaModel.namesText
                    hint: "do re mi fa sol la si"
                    onTextEdited: function(newTextValue) {
                        bonaModel.namesText = newTextValue
                    }
                    onAccepted: {
                        bonaModel.applyNames()
                    }
                }

                FlatButton {
                    text: "Bu hecelerle yaz"
                    enabled: bonaModel.canReanalyze && bonaModel.namesText !== ""
                    onClicked: {
                        bonaModel.applyNames()
                    }
                }
            }
        }

        // A newer speech recognition package on GitHub
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            visible: bonaModel.speechAvailable && bonaModel.speechUpdateText !== ""

            StyledTextLabel {
                Layout.fillWidth: true
                text: bonaModel.speechUpdateText
                horizontalAlignment: Text.AlignLeft
                wrapMode: Text.WordWrap
            }

            FlatButton {
                text: "İndir"
                onClicked: {
                    bonaModel.downloadSpeech()
                }
            }
        }

        // Without the speech recognition package
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            visible: !bonaModel.speechAvailable

            StyledTextLabel {
                Layout.fillWidth: true
                text: "Konuşma tanıma paketi (TurkScore Bona, yaklaşık 480 MB) kurulu değil. Kurulursa heceler çok daha "
                      + "doğru duyulur. Zip'i TurkScore zip'ini çıkardığınız yere çıkarıp TurkScore'u yeniden başlatın."
                horizontalAlignment: Text.AlignLeft
                wrapMode: Text.WordWrap
                opacity: 0.7
            }

            FlatButton {
                text: "İndir"
                onClicked: {
                    bonaModel.downloadSpeech()
                }
            }
        }

        StyledTextLabel {
            Layout.fillWidth: true
            text: (bonaModel.speechAvailable
                   ? "Heceler konuşma tanımayla duyulur, perdesiyle yazılır."
                   : bonaModel.taught
                   ? "Heceler öğretildi: do re mi fa sol la si sesin renginden tanınıp perdesiyle yazılır."
                   : "Heceler henüz öğretilmedi: yalnız ritim yazılır, notalar La olur.")
                  + " Kulaklık takarsanız metronom kayda girmez."
            horizontalAlignment: Text.AlignLeft
            wrapMode: Text.WordWrap
            opacity: 0.7
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            FlatButton {
                enabled: !root.busy || root.teaching
                accentButton: root.teaching
                text: root.teaching ? "Dur (öğret)" : (bonaModel.taught ? "Yeniden öğret" : "Heceleri öğret")
                onClicked: {
                    bonaModel.toggleTeaching()
                }
            }

            FlatButton {
                text: "Yeniden çözümle"
                enabled: bonaModel.canReanalyze
                onClicked: {
                    bonaModel.reanalyze()
                }
            }

            Item {
                Layout.fillWidth: true
            }

            FlatButton {
                text: "Kapat"
                onClicked: {
                    root.hide()
                }
            }
        }
    }
}
