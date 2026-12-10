/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Makam: the Finale-like tool bar on the left of the score, shown when Preferences >
 * Appearance > Arayüz is "Finale benzeri". Two columns of tools in groups. Each tool shows a
 * column beside the bar: the AEU accidentals for note input (the THM ones on a THM donanım),
 * its palette for the others (the mızrap arrows are at the top of the Artikülasyon palette);
 * Özellikler floats the Properties panel as a small window.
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
pragma ComponentBehavior: Bound

import QtQuick

import Muse.Ui
import Muse.UiComponents
import MuseScore.NotationScene
import MuseScore.Palette

Item {
    id: root

    visible: toolsModel.finaleMode
    width: visible ? toolBar.width + (sideColumn.visible ? sideColumn.width : 0) : 0

    readonly property int buttonSize: 36
    readonly property int buttonSpacing: 4
    readonly property int groupSpacing: 14
    readonly property int sideMargin: 6

    // SMuFL code points of the drawn icons
    readonly property string reversedFlat: ""   // koma bemol
    readonly property string slashedFlat: ""    // bakiye bemol
    readonly property string flat2Comma: ""     // THM ♭2 (Bravura)
    readonly property string sharp3Comma: ""    // THM ♯3 (Bravura)
    readonly property string timeSig5: ""
    readonly property string timeSig8: ""
    readonly property string eighthNote: ""   // note8thUp (Hızlı giriş)
    readonly property string finalBarline: "" // barlineFinal (Ölçü çizgisi; the user chose it)
    readonly property string repeatLeft: ""   // repeatLeft ||: (Tekrar)
    // the barline glyphs are one staff (an em) high and stand on the baseline: the same size and
    // baseline for both, so they look alike (the user asked for equal heights)
    readonly property int barlineGlyphSize: 20
    readonly property int allPalettesWidth: 300   // the column with all the palettes (Bütün paletler)

    // Makam: a colour for every tool button (toolGroups in reading order, two per row) for the
    // "pastel" and "raised" button styles (Preferences > Appearance > Araç düğmeleri). The user
    // asked for them (2026-12-11), after a picture of tiles that are light at the top and deeper
    // at the bottom, with white icons: the first seven are measured from it, the others are made
    // in the same way. The icons are white; the edge under a raised button is the bottom darkened.
    readonly property var toolColors: [
        { top: "#B5CAEB", bottom: "#7CA3E3" },   // Seçim: blue
        { top: "#F4C089", bottom: "#EF994D" },   // Nota girişi: orange
        { top: "#AADC9A", bottom: "#77BE69" },   // Hızlı giriş: green
        { top: "#B5ACF8", bottom: "#806DF4" },   // Usul: purple
        { top: "#A3DEF4", bottom: "#63C0E1" },   // Makam: sky
        { top: "#F1A997", bottom: "#EE8371" },   // THM: coral
        { top: "#EFD091", bottom: "#E3B15B" },   // Duyum: gold
        { top: "#F2B0D0", bottom: "#E57DB0" },   // Ölçü çizgisi: pink
        { top: "#9EE0D2", bottom: "#52C1AA" },   // Artikülasyon: turquoise
        { top: "#D3B0F2", bottom: "#A879E6" },   // Nüans: lavender
        { top: "#F4A3AE", bottom: "#E8707F" },   // Metin: rose
        { top: "#CDE58F", bottom: "#A6CC55" },   // Söz: lime
        { top: "#A9B8F5", bottom: "#6F86EA" },   // Tekrar: indigo
        { top: "#E9C9A6", bottom: "#D3A574" },   // Yerleşim: sand
        { top: "#A8E6C0", bottom: "#62C990" },   // Özellikler: mint
        { top: "#E7A9E4", bottom: "#CF73CA" }    // Bütün paletler: orchid
    ]

    // icon: an IconCode; drawn: "makam", "thm" or "usul" (music font glyphs), "ear" (a small ear
    // with an eighth note inside, Duyum) or "label" (the title);
    // action: a button that does something at once instead of choosing a tool
    readonly property var toolGroups: [
        [
            { id: "selection", title: "Seçim", icon: IconCode.PAN_SCORE,
              description: "Nota girişini kapatır; tıklayarak seçersiniz" },
            { id: "noteinput", title: "Nota girişi", icon: IconCode.NOTE_PLUS,
              description: "Nota girişini açar; yanında makam arızaları" },
            { id: "speedy", title: "Hızlı giriş (S)", drawn: "speedy", action: true,
              description: "İmleç gölge notadır: ↑/↓ çizgi ve aralıklarda gezer (Ctrl ile oktav), rakam nota değerini seçer, Enter notayı yazar, * yükseltir, - alçaltır. Esc ya da S kapatır" },
            { id: "usul", title: "Usul", drawn: "usul",
              description: "Usuller yanda açılır. Ölçüyü seçip usule tıklayın; Oluştur ile yenisini yapın" }
        ],
        [
            { id: "makam", title: "Makam", drawn: "makam",
              description: "Arel-Ezgi-Uzdilek değiştirici işaretleri ile Türk müziği makam donanımları eklenir. Makam donanımları yanda açılır. Ölçüyü seçip donanıma tıklayın; Oluştur ile yenisini yapın" },
            { id: "thm", title: "THM", drawn: "thm",
              description: "Halk müziği (TRT) donanımları yanda açılır: rakam koma sayısıdır (♭2 = 2 koma bemol). Ölçüyü seçip donanıma tıklayın" },
            { id: "duyum", title: "Duyum", drawn: "ear",
              description: "Notanın duyumunu natürele göre mandalla verir: −2 natürelden 2 mandal pest, +5 natürelden 5 mandal tiz, ±0 natürel (makam akordunun yerine geçer); 0~−4 natürelden başlar, notanın üçte birinden sonra 4 mandal peste kayar. Sentle de verilebilir (+50¢): Mandal | Sent anahtarı paleti değiştirir. İşareti notaya sürükleyin ya da notaları seçip tıklayın. İşaret soluk görünür, baskıda ve PDF'te çıkmaz" },
            { id: "barline", title: "Ölçü çizgisi", drawn: "barline",
              description: "Ölçü çizgileri" }
        ],
        [
            { id: "articulation", title: "Artikülasyon", icon: IconCode.ARTICULATION,
              description: "Mızrap okları ve artikülasyonlar" },
            { id: "dynamics", title: "Nüans", icon: IconCode.DYNAMIC_FORTE,
              description: "Nüanslar, kreşendo ve dekreşendo" },
            { id: "text", title: "Metin", drawn: "label",
              description: "Metinler (Hane, Teslim, Saz…)" },
            { id: "lyrics", title: "Söz", icon: IconCode.LYRICS, action: true,
              description: "Seçili notanın altına söz yazmaya başlar" }
        ],
        [
            { id: "repeat", title: "Tekrar", drawn: "repeat",
              description: "Tekrarlar ve atlamalar" },
            { id: "layout", title: "Yerleşim", icon: IconCode.LINE_BREAK,
              description: "Satır sonu, sayfa sonu, boşluklar" },
            { id: "properties", title: "Özellikler", icon: IconCode.CONFIGURE, action: true,
              description: "Seçili öğenin özelliklerini küçük bir pencerede açar ya da kapatır" },
            { id: "allpalettes", title: "Bütün paletler", icon: IconCode.GRID,
              description: "Bütün paletleri sağdaki sütunda açar, bir daha basınca gizler (kiriş, süsleme notası, çizgiler…)" }
        ]
    ]

    MakamToolsModel {
        id: toolsModel
    }

    Component.onCompleted: {
        toolsModel.load()
    }

    function toolTitle(toolId) {
        for (let g = 0; g < root.toolGroups.length; ++g) {
            for (let i = 0; i < root.toolGroups[g].length; ++i) {
                if (root.toolGroups[g][i].id === toolId) {
                    return root.toolGroups[g][i].title
                }
            }
        }
        return ""
    }

    function onToolClicked(toolId) {
        // Makam: one menu at a time on the right of the tool bar (the user asked for it, 2026-12-11):
        // Bütün paletler opens all the palettes in the column, a second click hides them; Özellikler
        // opens or closes its window and hides the column; any other button closes the window
        // (MakamToolsModel::selectTool) and opens its own column
        if (toolId === "allpalettes") {
            toolsModel.selectTool(toolsModel.activeTool === "allpalettes" ? "selection" : "allpalettes")
        } else if (toolId === "speedy") {
            toolsModel.toggleSpeedy()
        } else if (toolId === "properties") {
            if (sideColumn.showsPalette || sideColumn.showsAllPalettes) {
                toolsModel.selectTool("selection")   // hides the column (and closes the window)
            }
            toolsModel.toggleProperties()
        } else {
            toolsModel.selectTool(toolId)
        }
    }

    Rectangle {
        id: toolBar

        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 2 * root.buttonSize + root.buttonSpacing + 2 * root.sideMargin

        color: ui.theme.backgroundPrimaryColor

        Rectangle {
            // the line on the right of the tool bar
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: 1
            color: ui.theme.strokeColor
        }

        Column {
            anchors.top: parent.top
            anchors.topMargin: 6
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: root.groupSpacing

            Repeater {
                model: root.toolGroups

                delegate: Grid {
                    id: group

                    required property var modelData
                    required property int index

                    columns: 2
                    spacing: root.buttonSpacing

                    Repeater {
                        model: group.modelData

                        // a tool button: an icon of the UI font, or glyphs of the music font
                        delegate: FlatButton {
                            id: toolButton

                            required property var modelData
                            required property int index
                            readonly property var tool: modelData

                            width: root.buttonSize
                            height: root.buttonSize

                            enabled: toolsModel.hasNotation
                            icon: tool.icon !== undefined ? tool.icon : IconCode.NONE
                            toolTipTitle: tool.title
                            toolTipDescription: tool.description

                            // the tool is chosen (or speedy entry is on)
                            readonly property bool active: tool.id === "speedy" ? toolsModel.speedy
                                                                                : !tool.action && toolsModel.activeTool === tool.id
                            // Makam: pastel buttons ("pastel", "raised") or the theme's flat ones ("plain")
                            readonly property bool colored: toolsModel.buttonStyle !== "plain"
                            readonly property bool raised: toolsModel.buttonStyle === "raised"
                            // the buttons before this one: the groups above have 4 each
                            readonly property var colors: root.toolColors[(group.index * 4 + index) % root.toolColors.length]
                            readonly property color inkColor: colored ? "#FFFFFF" : ui.theme.fontPrimaryColor
                            // a raised button looks pressed down while it is chosen or held
                            readonly property bool pressedDown: active || mouseArea.pressed

                            accentButton: active && !colored
                            transparent: !accentButton
                            iconColor: inkColor

                            // Makam: the pastel face, under the icon (z -1: under the button's own
                            // background, which is transparent and only shows the hover tint)
                            Item {
                                anchors.fill: parent
                                z: -1
                                visible: toolButton.colored

                                // the shadow under a raised button
                                Rectangle {
                                    anchors.fill: parent
                                    anchors.topMargin: 3
                                    anchors.bottomMargin: -2
                                    radius: 6
                                    color: "#55000000"
                                    visible: toolButton.raised && !toolButton.pressedDown
                                }

                                // the darker edge: shows under the face of a raised button
                                Rectangle {
                                    anchors.fill: parent
                                    radius: 6
                                    color: Qt.darker(toolButton.colors.bottom, 1.3)
                                    visible: toolButton.raised
                                }

                                // the face: light at the top, deeper at the bottom; a pressed raised
                                // button is shaded from above
                                Rectangle {
                                    anchors.fill: parent
                                    anchors.topMargin: toolButton.raised && toolButton.pressedDown ? 2 : 0
                                    anchors.bottomMargin: !toolButton.raised ? 0 : toolButton.pressedDown ? 1 : 3
                                    radius: 6
                                    border.width: toolButton.active ? 2 : (toolButton.raised ? 1 : 0)
                                    border.color: toolButton.active ? "#FFFFFF" : Qt.lighter(toolButton.colors.top, 1.08)

                                    gradient: Gradient {
                                        GradientStop {
                                            position: 0.0
                                            color: toolButton.raised && toolButton.pressedDown ? Qt.darker(toolButton.colors.top, 1.12)
                                                                                               : toolButton.colors.top
                                        }
                                        GradientStop {
                                            position: 1.0
                                            color: toolButton.colors.bottom
                                        }
                                    }
                                }
                            }

                            onClicked: {
                                root.onToolClicked(tool.id)
                            }

                            // Makam: a reversed flat low on the left, a slashed flat high on the right
                            Item {
                                anchors.fill: parent
                                visible: toolButton.tool.drawn === "makam"

                                Text {
                                    x: 7
                                    y: 27 - baselineOffset
                                    text: root.reversedFlat
                                    color: toolButton.inkColor
                                    font.family: ui.theme.musicalFont.family
                                    font.pixelSize: 28
                                }

                                Text {
                                    x: 17
                                    y: 19 - baselineOffset
                                    text: root.slashedFlat
                                    color: toolButton.inkColor
                                    font.family: ui.theme.musicalFont.family
                                    font.pixelSize: 28
                                }
                            }

                            // THM: Si ♭2 low on the left, Fa ♯3 high on the right (Bravura: Leland
                            // has no THM accidentals)
                            Item {
                                anchors.fill: parent
                                visible: toolButton.tool.drawn === "thm"

                                Text {
                                    x: 6
                                    y: 27 - baselineOffset
                                    text: root.flat2Comma
                                    color: toolButton.inkColor
                                    font.family: toolsModel.thmFontFamily
                                    font.pixelSize: 24
                                }

                                Text {
                                    x: 19
                                    y: 18 - baselineOffset
                                    text: root.sharp3Comma
                                    color: toolButton.inkColor
                                    font.family: toolsModel.thmFontFamily
                                    font.pixelSize: 24
                                }
                            }

                            // Usul: 5 over 8 without a fraction line, the time signature digits of the
                            // music font (as in the Usul palette)
                            Item {
                                anchors.fill: parent
                                visible: toolButton.tool.drawn === "usul"

                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    y: 11 - baselineOffset
                                    text: root.timeSig5
                                    color: toolButton.inkColor
                                    font.family: ui.theme.musicalFont.family
                                    font.pixelSize: 28
                                }

                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    y: 25 - baselineOffset
                                    text: root.timeSig8
                                    color: toolButton.inkColor
                                    font.family: ui.theme.musicalFont.family
                                    font.pixelSize: 28
                                }
                            }

                            // Hızlı giriş: an eighth note with speed lines on its left
                            Item {
                                anchors.fill: parent
                                visible: toolButton.tool.drawn === "speedy"

                                Repeater {
                                    model: [ { y: 12, w: 9 }, { y: 17, w: 12 }, { y: 22, w: 9 } ]

                                    delegate: Rectangle {
                                        required property var modelData
                                        x: 15 - modelData.w
                                        y: modelData.y
                                        width: modelData.w
                                        height: 1.5
                                        radius: 0.75
                                        color: toolButton.inkColor
                                        opacity: 0.7
                                    }
                                }

                                Text {
                                    x: 16
                                    y: 29 - baselineOffset
                                    text: root.eighthNote
                                    color: toolButton.inkColor
                                    font.family: ui.theme.musicalFont.family
                                    font.pixelSize: 26
                                }
                            }

                            // Duyum: a small ear (its outer rim, drawn) with an upright eighth note
                            // inside it (the user chose it, 2026-12-05)
                            Canvas {
                                id: earCanvas

                                anchors.fill: parent
                                visible: toolButton.tool.drawn === "ear"

                                readonly property color inkColor: toolButton.inkColor
                                onInkColorChanged: requestPaint()

                                onPaint: {
                                    const ctx = getContext("2d")
                                    ctx.reset()
                                    ctx.strokeStyle = inkColor
                                    ctx.fillStyle = inkColor
                                    ctx.lineCap = "round"
                                    ctx.lineJoin = "round"

                                    // the rim of the ear, from the top of the opening down to the lobe
                                    ctx.save()
                                    ctx.translate(0.8, 4.5)
                                    ctx.scale(0.75, 0.75)
                                    ctx.lineWidth = 2.2
                                    ctx.beginPath()
                                    ctx.moveTo(15.5, 15)
                                    ctx.bezierCurveTo(15.5, 8, 20, 4, 25, 4)
                                    ctx.bezierCurveTo(30.5, 4, 33, 8.5, 33, 13)
                                    ctx.bezierCurveTo(33, 17.5, 30, 19.5, 28.5, 22)
                                    ctx.bezierCurveTo(27, 24.5, 27.5, 29, 23.5, 31.5)
                                    ctx.bezierCurveTo(20.5, 33.2, 17.5, 31.5, 17, 29)
                                    ctx.stroke()
                                    ctx.restore()

                                    // the note head, slanted as in the music font
                                    ctx.save()
                                    ctx.translate(17.6, 20.6)
                                    ctx.rotate(-20 * Math.PI / 180)
                                    ctx.scale(2.1, 1.5)
                                    ctx.beginPath()
                                    ctx.arc(0, 0, 1, 0, 2 * Math.PI)
                                    ctx.fill()
                                    ctx.restore()

                                    // the stem and the flag
                                    ctx.lineWidth = 0.9
                                    ctx.beginPath()
                                    ctx.moveTo(19.5, 20.2)
                                    ctx.lineTo(19.5, 12)
                                    ctx.bezierCurveTo(20.4, 13.6, 22.3, 14.3, 21.6, 16.8)
                                    ctx.stroke()
                                }
                            }

                            // Ölçü çizgisi: the final barline, Tekrar: the start repeat, both of the
                            // music font, centred in the button
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: (root.buttonSize + root.barlineGlyphSize) / 2 - baselineOffset
                                visible: toolButton.tool.drawn === "barline" || toolButton.tool.drawn === "repeat"
                                text: toolButton.tool.drawn === "repeat" ? root.repeatLeft : root.finalBarline
                                color: toolButton.inkColor
                                font.family: ui.theme.musicalFont.family
                                font.pixelSize: root.barlineGlyphSize
                            }

                            // the title as the icon (Metin)
                            StyledTextLabel {
                                anchors.centerIn: parent
                                visible: toolButton.tool.drawn === "label"
                                text: toolButton.tool.title
                                font.pixelSize: 11
                                color: toolButton.inkColor
                            }
                        }
                    }
                }
            }
        }
    }

    // The column beside the tool bar: the accidentals of note input, or the palette of the tool
    Rectangle {
        id: sideColumn

        readonly property bool showsAccidentals: toolsModel.activeTool === "noteinput"
        readonly property bool showsAllPalettes: toolsModel.activeTool === "allpalettes"
        readonly property bool showsPalette: toolsModel.activeTool !== "noteinput" && toolsModel.activeTool !== "selection"
                                             && !showsAllPalettes

        anchors.left: toolBar.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: showsAllPalettes ? root.allPalettesWidth
                                : (showsPalette ? paletteColumn.implicitWidth : 2 * root.buttonSize + root.buttonSpacing) + 2 * root.sideMargin

        visible: showsAccidentals || showsPalette || showsAllPalettes
        color: ui.theme.backgroundPrimaryColor

        Rectangle {
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: 1
            color: ui.theme.strokeColor
        }

        // the cells of the two accidental columns, row by row (null: an empty cell): naturel
        // alone on the first row, then sharp | flat pairs from koma to büyük mücennep
        function accidentalCells() {
            const all = toolsModel.accidentals
            const naturals = all.filter(a => a.column === "natural")
            const sharps = all.filter(a => a.column === "sharp")
            const flats = all.filter(a => a.column === "flat")
            let cells = []
            for (const n of naturals) {
                cells.push(n, null)
            }
            for (let i = 0; i < Math.max(sharps.length, flats.length); ++i) {
                cells.push(i < sharps.length ? sharps[i] : null, i < flats.length ? flats[i] : null)
            }
            return cells
        }

        Grid {
            anchors.top: parent.top
            anchors.topMargin: 6
            anchors.horizontalCenter: parent.horizontalCenter
            visible: sideColumn.showsAccidentals

            columns: 2
            spacing: root.buttonSpacing

            Repeater {
                model: sideColumn.accidentalCells()

                delegate: FlatButton {
                    id: accidentalButton

                    required property var modelData

                    width: root.buttonSize
                    height: root.buttonSize

                    opacity: modelData ? 1 : 0
                    enabled: Boolean(modelData) && toolsModel.hasNotation
                    toolTipTitle: modelData ? modelData.title : ""
                    transparent: true

                    onClicked: {
                        toolsModel.applyAccidental(accidentalButton.modelData.id)
                    }

                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: 23 - baselineOffset
                        text: accidentalButton.modelData ? accidentalButton.modelData.glyph : ""
                        color: ui.theme.fontPrimaryColor
                        // Makam: the THM accidentals (THM donanım) are Bravura glyphs
                        font.family: accidentalButton.modelData && accidentalButton.modelData.bravura
                                     ? toolsModel.thmFontFamily : ui.theme.musicalFont.family
                        font.pixelSize: 26
                    }
                }
            }
        }

        // Duyum: show the makam values over the notes, show the invisible duyum marks (grey) or not,
        // and remove the marks of the selection; under them the Mandal | Sent switch
        Column {
            id: duyumControls

            anchors.top: parent.top
            anchors.topMargin: 6
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: root.buttonSpacing
            visible: toolsModel.activeTool === "duyum"

        Grid {
            anchors.horizontalCenter: parent.horizontalCenter
            columns: 2
            spacing: root.buttonSpacing

            FlatButton {
                width: root.buttonSize
                height: root.buttonSize
                enabled: toolsModel.hasNotation
                icon: IconCode.TUNING_FORK
                accentButton: toolsModel.showTuning
                transparent: !accentButton
                toolTipTitle: "Makam akordunu göster"
                toolTipDescription: "Her notanın üstüne şu an çaldığı değeri yazar: natürele göre mandal (Segâh −3, Eviç +5) ya da sent (alttaki Mandal | Sent anahtarı). Natürel çalan notalara yazmaz; duyum işaretli notalar mavi. Yalnız ekranda; baskıda ve PDF'te çıkmaz"
                onClicked: {
                    toolsModel.toggleShowTuning()
                }
            }

            FlatButton {
                width: root.buttonSize
                height: root.buttonSize
                enabled: toolsModel.hasNotation
                icon: toolsModel.showInvisible ? IconCode.EYE_OPEN : IconCode.EYE_CLOSED
                accentButton: toolsModel.showInvisible
                transparent: !accentButton
                toolTipTitle: "Görünmezleri göster"
                toolTipDescription: "Duyum işaretleri ve öteki görünmez öğeler notada soluk görünür. Kapalıyken gizlenir; baskıda ve PDF'te hiçbir zaman çıkmazlar"
                onClicked: {
                    toolsModel.toggleShowInvisible()
                }
            }

            FlatButton {
                width: root.buttonSize
                height: root.buttonSize
                enabled: toolsModel.hasNotation
                icon: IconCode.DELETE_TANK
                transparent: true
                toolTipTitle: "Duyum işaretlerini kaldır"
                toolTipDescription: "Seçili notaların (ya da seçili işaretlerin) duyum işaretlerini siler; notalar makam akordundaki sesine döner"
                onClicked: {
                    toolsModel.removeDuyum()
                }
            }
        }

        // Mandal | Sent: the unit of new marks (the palette below) and of the values on screen;
        // shared with the Makam window. A mark keeps its own unit.
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 0

            Repeater {
                model: [ { cents: false, text: "Mandal" }, { cents: true, text: "Sent" } ]

                FlatButton {
                    required property var modelData

                    width: Math.max(paletteColumn.width / 2 - 2, root.buttonSize + root.buttonSpacing / 2)
                    height: 24
                    text: modelData.text
                    // small, so that "Mandal" fits half the column
                    textFont: Qt.font({ family: ui.theme.bodyFont.family, pixelSize: 11 })
                    accentButton: toolsModel.duyumInCents === modelData.cents
                    transparent: !accentButton
                    toolTipTitle: modelData.cents ? "Sent" : "Mandal"
                    toolTipDescription: "Yeni duyum işaretleri ve notaların üstündeki değerler "
                                        + (modelData.cents ? "sentle (+50¢)" : "mandalla (+3; 1 mandal = 16,67 sent)")
                                        + " yazılır. Konmuş işaretler kendi biriminde kalır; seçili işaretin penceresinden çevrilebilir. Makam akordu penceresiyle ortak"
                    onClicked: {
                        toolsModel.duyumInCents = modelData.cents
                    }
                }
            }
        }
        }

        // Bütün paletler: the whole palette list (as the Palettes panel) in the column, made when
        // first shown
        NavigationSection {
            id: allPalettesNavSection
            name: "MakamAllPalettes"
            enabled: sideColumn.showsAllPalettes
            order: 3
        }

        Loader {
            anchors.fill: parent
            anchors.rightMargin: 1
            active: sideColumn.showsAllPalettes
            visible: active

            sourceComponent: PalettesPanel {
                navigationSection: allPalettesNavSection
            }
        }

        ToolPaletteColumn {
            id: paletteColumn

            anchors.top: duyumControls.visible ? duyumControls.bottom : parent.top
            anchors.topMargin: duyumControls.visible ? root.buttonSpacing : 6
            anchors.bottom: parent.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            width: implicitWidth

            visible: sideColumn.showsPalette
            // the Duyum tool shows its cent palette when the switch is on Sent
            tool: !sideColumn.showsPalette ? ""
                  : toolsModel.activeTool === "duyum" && toolsModel.duyumInCents ? "duyum-sent" : toolsModel.activeTool
            title: root.toolTitle(toolsModel.activeTool)
        }
    }
}
