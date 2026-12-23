// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Niratan

Item {
    id: root

    required property SasayakiViewModel player

    component ChapterRow: InspectorListRow {
        id: chapterRow

        required property var modelData
        required property int index

        readonly property bool current: root.player.currentAudiobookChapterId === chapterRow.modelData.id
        width: ListView.view.width - ListView.view.leftMargin - ListView.view.rightMargin
        selected: current
        Accessible.name: modelData.title
        onClicked: root.player.seekToAudiobookChapter(chapterRow.modelData.id)

        contentItem: RowLayout {
            spacing: Theme.spacingSm

            Item {
                Layout.preferredWidth: Theme.readerChapterIndent
                Layout.preferredHeight: Theme.readerChapterMarkerHeight

                Icon {
                    anchors.centerIn: parent
                    visible: chapterRow.current
                    name: "speaker.wave.2.fill"
                    size: Theme.readerChapterMarkerGlyph
                    color: Theme.accent
                }

                Rectangle {
                    anchors.centerIn: parent
                    visible: !chapterRow.current
                    implicitWidth: Theme.spacingXs
                    implicitHeight: implicitWidth
                    radius: Theme.rowSubtitleSpacing
                    color: Qt.rgba(Theme.textSecondary.r, Theme.textSecondary.g,
                                   Theme.textSecondary.b, 0.5)
                }
            }

            StyledLabel {
                Layout.fillWidth: true
                text: chapterRow.modelData.title
                textStyle: Theme.calloutFont
                weight: chapterRow.current ? Theme.weightSemibold : Theme.weightRegular
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }

            StyledLabel {
                Layout.leftMargin: Theme.spacingSm
                Layout.alignment: Qt.AlignVCenter
                text: PlayerKeys.formatTime(chapterRow.modelData.startTime)
                secondary: true
                textStyle: Theme.captionFont
                monospacedDigits: true
            }
        }
    }

    ListStatus {
        visible: !root.player.isLoadingAudiobookChapters && root.player.chapters.length === 0
        symbol: "list.bullet"
        text: qsTr("No Chapters")
    }

    ListStatus {
        visible: root.player.isLoadingAudiobookChapters
        busy: true
        text: qsTr("Loading Chapters...")
    }

    InspectorList {
        anchors.fill: parent
        visible: !root.player.isLoadingAudiobookChapters && root.player.chapters.length > 0
        model: root.player.chapters
        spacing: Theme.readerListSpacing
        leftMargin: Theme.readerListInset
        rightMargin: Theme.readerListInset
        bottomMargin: Theme.readerListBottomInset

        delegate: ChapterRow {}
    }
}
