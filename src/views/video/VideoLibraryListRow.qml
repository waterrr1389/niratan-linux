// SPDX-License-Identifier: GPL-3.0-or-later
//
// The size, date and playback texts come formatted in the row data (sizeText,
// modifiedText, playbackText).
pragma ComponentBehavior: Bound

import QtQuick
import Niratan

VideoLibraryItem {
    id: row

    readonly property string modifiedText: rowData ? rowData.modifiedText : ""
    // Opaque, so the thumbnail's corner mask can match the highlight.
    readonly property color selectionColor: Qt.tint(Theme.windowBackground,
                                                    Qt.alpha(Theme.accent,
                                                             Theme.videoRowSelectionOpacity))

    implicitHeight: Math.max(artwork.height, textColumn.implicitHeight) + Theme.videoRowInset

    function parentPath() {
        if (!rowData)
            return ""
        var path = rowData.path
        return path.substring(0, path.lastIndexOf("/"))
    }

    ContinuousRectangle {
        anchors.fill: parent
        anchors.leftMargin: Theme.videoRowInset
        anchors.rightMargin: Theme.videoRowInset
        radius: Theme.videoRowSelectionRadius
        color: row.selectionColor
        visible: row.selected
    }

    MediaThumbnail {
        id: artwork

        x: Theme.videoRowLeading
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.videoRowThumbnailWidth
        height: implicitHeight
        radius: Theme.videoRowThumbnailRadius
        surroundColor: row.selected ? row.selectionColor : Theme.windowBackground
        source: row.thumbnailUrl

        ProgressTrack {
            objectName: "progressTrack"

            readonly property real progress: row.progress

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: Theme.videoRowInset
            height: Theme.videoRowTrackHeight
            value: row.progress
            visible: row.hasPlayback && !row.isFinished && row.progress > 0
        }
    }

    Column {
        id: textColumn

        anchors.left: artwork.right
        anchors.leftMargin: Theme.videoRowTextSpacing
        anchors.right: stateText.left
        anchors.rightMargin: Theme.videoRowTrailing
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.spacingXs

        Row {
            width: parent.width
            spacing: Theme.videoMetaSpacing

            Icon {
                id: favoriteStar

                objectName: "favoriteStar"

                visible: row.isFavorite
                anchors.verticalCenter: parent.verticalCenter
                name: "star.fill"
                size: Theme.videoFavoriteGlyph
                color: Theme.popupWarning
            }

            StyledLabel {
                width: parent.width - (row.isFavorite ? favoriteStar.width + parent.spacing : 0)
                text: row.displayTitle
                textStyle: Theme.calloutFont
                weight: Theme.weightMedium
                elide: Text.ElideMiddle
            }
        }

        // The source and the size stay, the folder and date drop first when the
        // row is narrow.
        Row {
            width: parent.width
            spacing: Theme.videoMetaSpacing
            clip: true

            StyledLabel {
                text: row.rowData ? row.rowData.sourceName : ""
                textStyle: Theme.captionFont
                secondary: true
                elide: Text.ElideRight
            }
            StyledLabel {
                visible: row.width >= Theme.videoRowDetailWidth && row.rowData
                         && row.rowData.parentFolder.length > 0
                text: "\u00b7"
                textStyle: Theme.captionFont
                tertiary: true
            }
            StyledLabel {
                visible: row.width >= Theme.videoRowDetailWidth && row.rowData
                         && row.rowData.parentFolder.length > 0
                text: row.rowData ? row.rowData.parentFolder : ""
                textStyle: Theme.captionFont
                secondary: true
                elide: Text.ElideRight
            }
            StyledLabel {
                text: "\u00b7"
                textStyle: Theme.captionFont
                tertiary: true
            }
            StyledLabel {
                text: row.rowData ? row.rowData.sizeText : ""
                textStyle: Theme.captionFont
                secondary: true
            }
            StyledLabel {
                visible: row.width >= Theme.videoRowDetailWidth && row.modifiedText.length > 0
                text: "\u00b7"
                textStyle: Theme.captionFont
                tertiary: true
            }
            StyledLabel {
                visible: row.width >= Theme.videoRowDetailWidth && row.modifiedText.length > 0
                text: row.modifiedText
                textStyle: Theme.captionFont
                secondary: true
            }
        }
    }

    Row {
        id: stateText

        anchors.right: parent.right
        anchors.rightMargin: Theme.videoRowTrailing
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.spacingXs

        Icon {
            visible: row.hasPlayback && row.isFinished
            anchors.verticalCenter: parent.verticalCenter
            name: "checkmark.circle.fill"
            size: Theme.videoRowStateGlyph
            color: Theme.textSecondary
        }

        StyledLabel {
            text: row.rowData ? row.rowData.playbackText : ""
            color: row.isFinished ? Theme.textSecondary : Theme.accent
            textStyle: Theme.captionFont
            weight: Theme.weightMedium
            monospacedDigits: true
        }
    }
}
