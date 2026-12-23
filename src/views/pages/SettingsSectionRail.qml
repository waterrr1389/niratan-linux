// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import Niratan

Rectangle {
    id: sidebar

    property int selected: 1
    property real toolbarInset: 0
    readonly property int toolbarHeight: Theme.sourceListToolbarHeight
    readonly property var sections: [
        { key: "profiles", title: qsTr("Profiles"), symbol: "person.crop.circle.badge.checkmark" },
        { key: "appearance", title: qsTr("Appearance"), symbol: "paintpalette" },
        { key: "dictionaries", title: qsTr("Dictionaries"), symbol: "character.book.closed.ja" },
        { key: "anki", title: qsTr("Anki"), symbol: "tray.full" },
        { key: "jiten", title: qsTr("Jiten"), symbol: "checklist" },
        { key: "statistics", title: qsTr("Statistics"), symbol: "chart.xyaxis.line" },
        { key: "sasayaki", title: qsTr("Sasayaki (Audiobooks)"), symbol: "waveform" },
        { key: "wordAudio", title: qsTr("Word Audio"), symbol: "speaker.wave.2.fill" },
        { key: "video", title: qsTr("Video"), symbol: "play.rectangle" },
        { key: "jimaku", title: qsTr("Jimaku"), symbol: "captions.bubble" },
        { key: "subdl", title: qsTr("SubDL"), symbol: "captions.bubble" },
        { key: "sync", title: qsTr("Syncing"), symbol: "cloud" }
    ]

    objectName: "settingsColumn"
    color: Theme.columnBackground
    activeFocusOnTab: true
    Keys.onUpPressed: selected = Math.max(0, selected - 1)
    Keys.onDownPressed: selected = Math.min(sections.length - 1, selected + 1)

    SourceListTitle {
        objectName: "settingsTitle"
        leadingInset: sidebar.toolbarInset
        text: sidebar.sections[sidebar.selected].title
    }

    SourceListColumn {
        id: list

        anchors.fill: parent
        anchors.topMargin: sidebar.toolbarHeight

        Repeater {
            model: sidebar.sections

            delegate: Column {
                id: entry

                required property int index
                required property var modelData
                width: list.rows.width

                SourceListCaption {
                    visible: entry.index === 0 || entry.modelData.key === "statistics"
                        || entry.modelData.key === "video" || entry.modelData.key === "sync"
                    text: entry.index === 0 ? qsTr("Library")
                        : entry.modelData.key === "statistics" ? qsTr("Reader")
                        : entry.modelData.key === "video" ? qsTr("Video")
                        : qsTr("Sync & Data")
                }

                SourceListRow {
                    id: row

                    objectName: "settingsRow-" + entry.modelData.key
                    width: entry.width
                    title: entry.modelData.title
                    symbol: entry.modelData.symbol
                    selected: sidebar.selected === entry.index
                    tinted: true
                    Accessible.onPressAction: row.clicked()
                    onClicked: {
                        sidebar.forceActiveFocus()
                        sidebar.selected = entry.index
                    }
                }
            }
        }
    }
}
