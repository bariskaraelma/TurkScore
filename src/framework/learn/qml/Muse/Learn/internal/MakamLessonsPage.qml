/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * TurkScore (Makam Nota): the training tab of the Learn page. One block per section
 * (a folder in <app data>/makam-egitim), one card per lesson; a click opens the lesson score
 * in the Score tab, where it is played with the program's own player.
 */
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Muse.Ui
import Muse.UiComponents

Item {
    id: root

    property var sections: []
    property string intro: ""
    property string emptyText: "Ders bulunamadı. Dersler program klasöründeki makam-egitim klasöründe durur."
    property color backgroundColor: ui.theme.backgroundSecondaryColor
    property real sideMargin: 46

    signal lessonClicked(string path, string title)

    // Makam: a small raised (embossed) button for the pastel cards
    component RaisedButton: Item {
        id: btn

        property string label: ""
        signal clicked()

        width: btnText.implicitWidth + 24
        height: 30

        Rectangle { // the shadow under the button
            anchors.fill: parent
            anchors.topMargin: btnArea.pressed ? 0 : 2
            radius: 5
            color: "#40000000"
        }

        Rectangle {
            width: parent.width
            height: parent.height - 2
            y: btnArea.pressed ? 2 : 0
            radius: 5
            border.width: 1
            border.color: "#8c97a3"
            gradient: Gradient {
                GradientStop { position: 0.0; color: btnArea.containsMouse ? "#ffffff" : "#fbfcfd" }
                GradientStop { position: 1.0; color: btnArea.containsMouse ? "#e4ebf2" : "#d9e0e7" }
            }

            StyledTextLabel {
                id: btnText
                anchors.centerIn: parent
                text: btn.label
                color: "#1a3d66"
                font: ui.theme.bodyBoldFont
            }
        }

        MouseArea {
            id: btnArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: btn.clicked()
        }
    }

    StyledFlickable {
        id: flickable

        anchors.fill: parent
        contentWidth: width
        contentHeight: column.implicitHeight + root.sideMargin

        Column {
            id: column

            anchors.left: parent.left
            anchors.leftMargin: root.sideMargin
            anchors.right: parent.right
            anchors.rightMargin: root.sideMargin

            spacing: 32

            StyledTextLabel {
                width: parent.width
                visible: Boolean(root.intro)
                text: root.intro
                horizontalAlignment: Text.AlignLeft
                wrapMode: Text.WordWrap
                opacity: 0.85
            }

            StyledTextLabel {
                width: parent.width
                visible: root.sections.length === 0
                text: root.emptyText
                horizontalAlignment: Text.AlignLeft
                wrapMode: Text.WordWrap
            }

            Repeater {
                model: root.sections

                Column {
                    id: sectionColumn

                    required property var modelData

                    width: column.width
                    spacing: 14

                    StyledTextLabel {
                        text: sectionColumn.modelData.title
                        font: ui.theme.largeBodyBoldFont
                        horizontalAlignment: Text.AlignLeft
                    }

                    Flow {
                        width: parent.width
                        spacing: 16

                        Repeater {
                            model: sectionColumn.modelData.lessons

                            Rectangle {
                                id: card

                                required property var modelData

                                width: 300
                                height: Boolean(card.modelData.link) ? 150 : 120
                                // Makam: a lesson may bring its own pastel colour ("# renk:"); its texts are then dark
                                readonly property bool pastel: Boolean(modelData.color)
                                readonly property color inkColor: pastel ? "#1f2328" : ui.theme.fontPrimaryColor

                                radius: 6
                                color: pastel ? (mouseArea.containsMouse ? Qt.darker(modelData.color, 1.06) : modelData.color)
                                              : (mouseArea.containsMouse ? ui.theme.buttonColor : ui.theme.backgroundPrimaryColor)
                                border.width: mouseArea.containsMouse && pastel ? 2 : 1
                                border.color: mouseArea.containsMouse ? ui.theme.accentColor : (pastel ? Qt.darker(modelData.color, 1.25) : ui.theme.strokeColor)

                                Column {
                                    anchors.fill: parent
                                    anchors.margins: 14
                                    spacing: 6

                                    StyledTextLabel {
                                        width: parent.width
                                        text: card.modelData.title
                                        color: card.inkColor
                                        font: ui.theme.bodyBoldFont
                                        horizontalAlignment: Text.AlignLeft
                                    }

                                    StyledTextLabel {
                                        width: parent.width
                                        visible: Boolean(card.modelData.subtitle)
                                        text: card.modelData.subtitle || ""
                                        color: card.pastel ? "#3a4a5c" : ui.theme.accentColor
                                        horizontalAlignment: Text.AlignLeft
                                    }

                                    StyledTextLabel {
                                        width: parent.width
                                        visible: Boolean(card.modelData.notes)
                                        text: card.modelData.notes || ""
                                        color: card.inkColor
                                        opacity: 0.75
                                        horizontalAlignment: Text.AlignLeft
                                        verticalAlignment: Text.AlignTop
                                        wrapMode: Text.WordWrap
                                        maximumLineCount: Boolean(card.modelData.link) ? 2 : 3
                                    }
                                }

                                // Makam: raised buttons on a pastel card: open the seyir, open the makam's TDV article
                                Row {
                                    anchors.left: parent.left
                                    anchors.leftMargin: 14
                                    anchors.bottom: parent.bottom
                                    anchors.bottomMargin: 12
                                    spacing: 10
                                    visible: Boolean(card.modelData.link)
                                    z: 1

                                    RaisedButton {
                                        label: "▶  Seyri aç"
                                        onClicked: {
                                            ui.tooltip.hide(card, true)
                                            root.lessonClicked(card.modelData.path, card.modelData.title)
                                        }
                                    }

                                    RaisedButton {
                                        label: "İslâm Ansiklopedisi  ↗"
                                        onClicked: Qt.openUrlExternally(card.modelData.link)
                                    }
                                }

                                MouseArea {
                                    id: mouseArea

                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor

                                    onClicked: {
                                        ui.tooltip.hide(card, true)
                                        root.lessonClicked(card.modelData.path, card.modelData.title)
                                    }

                                    onContainsMouseChanged: {
                                        if (containsMouse && Boolean(card.modelData.notes)) {
                                            ui.tooltip.show(card, card.modelData.title, card.modelData.notes)
                                        } else {
                                            ui.tooltip.hide(card)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
