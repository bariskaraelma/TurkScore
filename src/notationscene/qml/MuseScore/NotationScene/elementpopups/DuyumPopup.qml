/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * TurkScore (MuseScore Studio fork for Turkish makam music)
 */
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import Muse.Ui
import Muse.UiComponents
import MuseScore.NotationScene

// Makam: the small popup of a duyum mark: its value in mandal from the natural (−12 … +12),
// numbers only, with − / + and ↑/↓; a glide mark has a start and an end value
AbstractElementPopup {
    id: root

    property alias notationViewNavigationSection: duyumNavPanel.section
    property alias navigationOrderStart: duyumNavPanel.order
    readonly property alias navigationOrderEnd: duyumNavPanel.order

    contentWidth: content.implicitWidth
    contentHeight: content.implicitHeight

    placementPolicies: PopupView.PreferAbove
    showArrow: true

    model: DuyumPopupModel {
        id: duyumModel
    }

    NavigationPanel {
        id: duyumNavPanel
        name: "DuyumPopup"
        direction: NavigationPanel.Horizontal
        accessible.name: "Duyum"

        onNavigationEvent: function(event) {
            if (event.type === NavigationEvent.Escape) {
                root.close()
            }
        }
    }

    ColumnLayout {
        id: content

        spacing: 10

        RowLayout {
            spacing: 8

            StyledTextLabel {
                text: duyumModel.isGlide ? "Başlangıç" : "Duyum"
                font: ui.theme.bodyBoldFont
            }

            IncrementalPropertyControl {
                id: fromControl

                Layout.preferredWidth: 96

                navigation.name: "DuyumFrom"
                navigation.panel: duyumNavPanel
                navigation.order: 1
                navigation.accessible.name: "Duyum " + fromControl.currentValue

                currentValue: duyumModel.from
                decimals: 0
                step: 1
                minValue: -duyumModel.maxValue
                maxValue: duyumModel.maxValue
                measureUnitsSymbol: duyumModel.cents ? "sent" : "mandal"
                validator: IntValidator { bottom: -duyumModel.maxValue; top: duyumModel.maxValue }

                onValueEdited: function(newValue) {
                    duyumModel.from = newValue
                }
                onAccepted: root.close()
                onEscaped: root.close()
            }

            StyledTextLabel {
                visible: duyumModel.isGlide
                text: "Bitiş"
                font: ui.theme.bodyBoldFont
            }

            IncrementalPropertyControl {
                id: toControl

                visible: duyumModel.isGlide
                Layout.preferredWidth: 96

                navigation.name: "DuyumTo"
                navigation.panel: duyumNavPanel
                navigation.order: 2
                navigation.accessible.name: "Bitiş " + toControl.currentValue

                currentValue: duyumModel.to
                decimals: 0
                step: 1
                minValue: -duyumModel.maxValue
                maxValue: duyumModel.maxValue
                measureUnitsSymbol: duyumModel.cents ? "sent" : "mandal"
                validator: IntValidator { bottom: -duyumModel.maxValue; top: duyumModel.maxValue }

                onValueEdited: function(newValue) {
                    duyumModel.to = newValue
                }
                onAccepted: root.close()
                onEscaped: root.close()
            }
        }

        // the mark's unit: a click converts it (mandal to cents exactly, cents to the nearest mandal)
        RowLayout {
            spacing: 8

            StyledTextLabel {
                text: "Birim"
                font: ui.theme.bodyBoldFont
            }

            Repeater {
                model: [ { cents: false, text: "Mandal" }, { cents: true, text: "Sent" } ]

                FlatButton {
                    required property var modelData
                    required property int index

                    Layout.preferredWidth: 72
                    Layout.preferredHeight: 26
                    text: modelData.text
                    accentButton: duyumModel.cents === modelData.cents
                    transparent: !accentButton

                    navigation.name: "DuyumUnit" + modelData.text
                    navigation.panel: duyumNavPanel
                    navigation.order: 4 + index

                    onClicked: {
                        duyumModel.cents = modelData.cents
                    }
                }
            }
        }

        CheckBox {
            id: glideCheck

            text: "Kayış (başlangıçtan bitişe kayar)"
            checked: duyumModel.isGlide

            navigation.name: "DuyumGlide"
            navigation.panel: duyumNavPanel
            navigation.order: 3

            onClicked: {
                duyumModel.isGlide = !checked
            }
        }
    }
}
