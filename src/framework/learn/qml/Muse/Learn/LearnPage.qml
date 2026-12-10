/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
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
import QtQuick.Controls
import QtQuick.Layouts

import Muse.Ui
import Muse.UiComponents
import Muse.Learn

import "internal"

FocusScope {
    id: root

    property alias color: background.color
    property string section: ""

    QtObject {
        id: prv

        readonly property int sideMargin: 46
    }

    NavigationSection {
        id: navSec
        name: "Learn"
        enabled: root.visible
        order: 3
        onActiveChanged: function(active) {
            if (active) {
                root.forceActiveFocus()
            }
        }
    }

    onSectionChanged: {
        if (!Boolean(root.section)) {
            return
        }

        tabBar.selectPage(root.section)
    }

    LearnPageModel {
        id: pageModel
    }

    // Makam: no pageModel.load(): the MuseScore video playlists are not fetched

    Rectangle {
        id: background
        anchors.fill: parent
        color: ui.theme.backgroundSecondaryColor
    }

    RowLayout {
        id: topLayout

        anchors.top: parent.top
        anchors.topMargin: prv.sideMargin
        anchors.left: parent.left
        anchors.leftMargin: prv.sideMargin
        anchors.right: parent.right
        anchors.rightMargin: prv.sideMargin

        spacing: 12

        NavigationPanel {
            id: navSearchPanel
            name: "LearnSearch"
            enabled: topLayout.enabled && topLayout.visible
            section: navSec
            order: 1
            accessible.name: qsTrc("learn", "Learn")
        }

        StyledTextLabel {
            id: learnLabel
            Layout.fillWidth: true

            text: qsTrc("learn", "Learn")
            font: ui.theme.titleBoldFont
            horizontalAlignment: Text.AlignLeft
        }

        SearchField {
            id: searchField

            Layout.preferredWidth: 220

            navigation.name: "LearnSearch"
            navigation.panel: navSearchPanel
            navigation.order: 1

            visible: false // Makam: the search was for the videos of the Get started tab

            onSearchTextChanged: {
                pageModel.setSearchText(searchText)
            }
        }
    }

    StyledTabBar {
        id: tabBar

        anchors.top: topLayout.bottom
        anchors.topMargin: prv.sideMargin
        anchors.left: parent.left
        anchors.leftMargin: prv.sideMargin
        anchors.right: parent.right
        anchors.rightMargin: prv.sideMargin

        // Makam: the training tab is the first one
        function pageIndex(pageName) {
            switch (pageName) {
            case "makam": return 0
            case "ozkan": return 1
            case "get-started": return 2
            //! NOTE: see https://github.com/musescore/MuseScore/issues/14886
            //case "advanced": return 1
            case "classes": return 3
            }

            return 0
        }

        function selectPage(pageName) {
            currentIndex = pageIndex(pageName)
        }

        NavigationPanel {
            id: navTabPanel
            name: "LearnTabs"
            section: navSec
            direction: NavigationPanel.Horizontal
            order: 2
            accessible.name: qsTrc("learn", "Learn tab bar")
            enabled: tabBar.enabled && tabBar.visible

            onNavigationEvent: function(event) {
                if (event.type === NavigationEvent.AboutActive) {
                    event.setData("controlName", tabBar.currentItem.navigation.name)
                }
            }
        }

        StyledTabButton {
            text: "Makam Eğitimi"

            navigation.name: "MakamEgitimi"
            navigation.panel: navTabPanel
            navigation.column: 0
        }

        StyledTabButton {
            text: "İsmail Hakkı Özkan Seyirleri"

            navigation.name: "OzkanSeyirleri"
            navigation.panel: navTabPanel
            navigation.column: 1
        }

        StyledTabButton {
            text: qsTrc("learn", "Get started")

            navigation.name: "Get started"
            navigation.panel: navTabPanel
            navigation.column: 2
        }

        //! NOTE: see https://github.com/musescore/MuseScore/issues/14886
        /*
        StyledTabButton {
            text: qsTrc("learn", "Advanced")

            navigation.name: "Advanced"
            navigation.panel: navTabPanel
            navigation.column: 2
        }
        */

        StyledTabButton {
            text: qsTrc("learn", "Classes")

            visible: pageModel.classesEnabled()

            navigation.name: "Classes"
            navigation.panel: navTabPanel
            navigation.column: 4
        }
    }

    StackLayout {
        anchors.top: tabBar.bottom
        anchors.topMargin: 28
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom

        currentIndex: tabBar.currentIndex

        MakamLessonsPage {
            id: makamComp

            sections: pageModel.makamLessons()
            backgroundColor: root.color
            sideMargin: prv.sideMargin

            onLessonClicked: function(path, title) {
                pageModel.openMakamLesson(path, title)
            }
        }

        MakamLessonsPage {
            id: ozkanComp

            sections: pageModel.ozkanLessons()
            intro: "İsmail Hakkı Özkan'ın TDV İslâm Ansiklopedisi makam maddelerinde verdiği seyir örnekleri. "
                   + "Bir karta tıklayınca seyir açılır: makamın akortuyla dinleyebilir, tempoyu düşürüp "
                   + "çalışabilirsiniz. Makamın anlatımı için kartın altındaki bağlantıdan ansiklopedi maddesini açın."
            emptyText: "Seyir bulunamadı. Seyirler program klasöründeki ozkan-seyirleri klasöründe durur."
            backgroundColor: root.color
            sideMargin: prv.sideMargin

            onLessonClicked: function(path, title) {
                pageModel.openMakamLesson(path, title)
            }
        }

        // Makam: TurkScore's own Başlarken cards in place of the MuseScore videos
        MakamLessonsPage {
            id: getStartedComp

            sections: pageModel.baslarkenLessons()
            intro: "TurkScore'u tanımak için kısa kılavuzlar. Bir karta tıklayınca küçük bir nota açılır: "
                   + "adımlar başlığın altında yazılı, alttaki ölçülerde deneyebilirsiniz. "
                   + "Kaydet yer sorar, kart değişmez. İnternet gerekmez."
            emptyText: "Kart bulunamadı. Kartlar program klasöründeki baslarken klasöründe durur."
            backgroundColor: root.color
            sideMargin: prv.sideMargin

            onLessonClicked: function(path, title) {
                pageModel.openMakamLesson(path, title)
            }
        }


        //! NOTE: see https://github.com/musescore/MuseScore/issues/14886
        /*
        Playlist {
            id: advancedComp

            playlist: pageModel.advancedPlaylist

            navigation.section: navSec
            navigation.order: 4
            navigation.name: "LearnAdvanced"
            navigation.accessible.name: qsTrc("learn", "Advanced") + navigation.directionInfo

            backgroundColor: root.color
            sideMargin: prv.sideMargin
        }
        */

        // Makam: the Classes tab is kept for future notation-writing lessons; the original
        // classes page (Marc Sabatella) is not shown
        Item {
            id: classesComp

            visible: pageModel.classesEnabled()

            StyledTextLabel {
                anchors.left: parent.left
                anchors.leftMargin: prv.sideMargin
                anchors.right: parent.right
                anchors.rightMargin: prv.sideMargin
                text: "Nota yazma eğitimi yakında burada olacak."
                horizontalAlignment: Text.AlignLeft
                wrapMode: Text.WordWrap
                opacity: 0.85
            }
        }
    }
}
