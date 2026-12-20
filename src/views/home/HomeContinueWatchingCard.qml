// SPDX-License-Identifier: GPL-3.0-or-later
//
// Continue watching: up to three rows of the video library's Continue
// Watching (HomeViewModel.continueWatching), each its 16:9 frame from the
// library's thumbnail map, display title, playback line and progress, as the
// poster card shows them. A click on an entry opens the video; the card
// itself opens nothing. The entries stand side by side while each can be at
// least homeWatchingEntryMinimumWidth wide; in a narrower card they become a
// list, each frame beside its text.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Niratan

HomeCard {
    id: card

    property var rows: []
    // The page's VideoLibraryViewModel: thumbnail URLs and requests.
    property VideoLibraryViewModel library

    signal openRequested(var row)

    interactive: false
    symbol: "play.rectangle"
    caption: qsTr("Continue Watching")

    GridLayout {
        id: entries

        readonly property bool listed: width < card.rows.length * Theme.homeWatchingEntryMinimumWidth
                                       + (card.rows.length - 1) * columnSpacing

        Layout.fillWidth: true
        columns: entries.listed ? 1 : Math.max(1, card.rows.length)
        columnSpacing: Theme.spacingMd
        rowSpacing: Theme.spacingMd

        Repeater {
            model: card.rows

            delegate: HomePressable {
                id: entry

                required property var modelData
                readonly property var playback: entry.modelData.playback ?? null

                objectName: "homeWatchingEntry"
                Layout.fillWidth: true
                Layout.preferredWidth: Theme.homeWatchingEntryMinimumWidth
                Layout.alignment: Qt.AlignTop
                implicitHeight: entries.listed ? Math.max(thumbnail.height, texts.implicitHeight)
                                               : thumbnail.height + Theme.spacingXs + texts.implicitHeight
                onClicked: card.openRequested(entry.modelData)
                Component.onCompleted: card.library?.requestThumbnail(entry.modelData.id)

                MediaThumbnail {
                    id: thumbnail

                    width: entries.listed ? Theme.homeWatchingListThumbnailWidth : entry.width
                    height: implicitHeight
                    source: card.library ? (card.library.thumbnailUrls[entry.modelData.id] ?? "") : ""
                    surroundColor: card.surfaceColor
                }

                Column {
                    id: texts

                    x: entries.listed ? thumbnail.width + Theme.spacingSm : 0
                    y: entries.listed ? Math.max(0, (thumbnail.height - implicitHeight) / 2)
                                      : thumbnail.height + Theme.spacingXs
                    width: entry.width - x
                    spacing: Theme.spacingXs

                    StyledLabel {
                        width: parent.width
                        text: entry.modelData.displayTitle
                        textStyle: Theme.calloutFont
                        weight: Theme.weightSemibold
                        elide: Text.ElideRight
                    }

                    StyledLabel {
                        width: parent.width
                        text: entry.modelData.playbackText ?? ""
                        textStyle: Theme.captionFont
                        secondary: true
                        monospacedDigits: true
                        elide: Text.ElideRight
                    }

                    ProgressTrack {
                        width: parent.width
                        height: Theme.videoOverlayTrackHeight
                        value: entry.playback && entry.playback.progress !== undefined
                               ? entry.playback.progress : 0
                    }
                }
            }
        }
    }
}
