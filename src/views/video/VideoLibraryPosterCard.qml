// SPDX-License-Identifier: GPL-3.0-or-later
//
// One poster card in the video library grid, following
// Features/Video/VideoLibraryView.swift `VideoLibraryPosterCardView`,
// `VideoLibraryPosterArtworkView`, `VideoLibraryProgressTrack`,
// `VideoLibraryPlaybackText.state` and `.location`, `VideoThumbnailImageView`
// and `VideoLibraryItemContextMenu` (local branch).
//
// The card draws the item's cached frame over its 16:9 film placeholder (the
// placeholder alone without a URL) with the favorite star, the
// playback overlay (a check and "Watched", otherwise the remaining time or
// position and a progress track), a play glyph on hover, an accent ring when
// selected, the two-line display title and the "parentFolder · fileSize" line.
// The size and playback texts come formatted in the row data (sizeText,
// playbackText). Clicking opens; the context menu matches the list row's.
//
// Motion is the book card's: the card lifts and grows a little while hovered
// and sinks while pressed (CardLift; no shadow, posters have none), the play
// glyph fades in and out with the hover (HoverFade), and the card takes part
// in the library's staggered entrance (GridEntrance, driven by
// VideoLibraryContent).
pragma ComponentBehavior: Bound

import QtQuick
import Niratan

VideoLibraryItem {
    id: card

    property real posterWidth: Theme.videoPosterDefaultWidth

    width: posterWidth
    implicitHeight: artwork.height + Theme.videoPosterTitleSpacing + titleText.height
                    + Theme.videoPosterLineSpacing + locationText.height
    scale: lift.cardScale
    opacity: entrance.progress
    transform: Translate {
        y: entrance.offsetY + lift.offset
    }

    HoverHandler {
        id: hoverHandler
    }

    // Passive: it only watches the left button, so clicks, the context menu
    // and the list's flicking are left to the other handlers.
    PointHandler {
        id: pressHandler

        acceptedButtons: Qt.LeftButton
    }

    CardLift {
        id: lift

        hovered: hoverHandler.hovered
        pressed: pressHandler.active
        hoverLift: Theme.cardHoverLift
        hoverScale: Theme.cardHoverScale
        pressScale: Theme.cardPressScale
    }

    GridEntrance {
        id: entrance

        key: card.rowID
        rise: Theme.cardEntranceRise
    }

    MediaThumbnail {
        id: artwork

        width: parent.width
        height: implicitHeight
        source: card.thumbnailUrl

        // The playback scrim keeps the overlay legible on the placeholder;
        // VideoLibraryPosterArtworkView's LinearGradient runs clear to black.
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: parent.height * Theme.videoPosterScrimShare
            // Overlays draw above the thumbnail's corner mask, so the scrim
            // rounds its own bottom corners to stay inside the artwork.
            bottomLeftRadius: artwork.radius
            bottomRightRadius: artwork.radius
            visible: card.hasPlayback
            gradient: Gradient {
                GradientStop { position: 0.0; color: "transparent" }
                GradientStop { position: 1.0; color: Theme.mediaOverlayScrim }
            }
        }

        MediaCue {
            objectName: "favoriteStar"

            anchors.top: parent.top
            anchors.left: parent.left
            anchors.margins: Theme.videoPosterOverlayInset
            implicitWidth: Theme.videoFavoriteBadgeDiameter
            visible: card.isFavorite
            symbol: "star.fill"
            glyphSize: Theme.videoFavoriteGlyph
            glyphColor: Theme.popupWarning
        }

        Column {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: Theme.videoPosterOverlayInset
            spacing: Theme.videoMetaSpacing
            visible: card.hasPlayback

            Row {
                anchors.right: parent.right
                spacing: Theme.spacingXs

                Icon {
                    visible: card.isFinished
                    anchors.verticalCenter: parent.verticalCenter
                    name: "checkmark"
                    size: Theme.videoPlaybackGlyph
                    color: Theme.overlayForeground
                }

                StyledLabel {
                    anchors.verticalCenter: parent.verticalCenter
                    text: card.rowData ? card.rowData.playbackText : ""
                    color: Theme.overlayForeground
                    textStyle: Theme.captionFont
                    weight: Theme.weightSemibold
                    monospacedDigits: true
                }
            }

            ProgressTrack {
                objectName: "progressTrack"

                readonly property real progress: card.progress

                width: parent.width
                height: Theme.videoOverlayTrackHeight
                onMedia: true
                value: card.progress
                visible: card.hasPlayback && !card.isFinished && card.progress > 0
            }
        }

        // The play glyph appears on hover, as VideoLibraryPosterCardView does.
        MediaCue {
            id: playCue

            anchors.centerIn: parent
            implicitWidth: Theme.videoPlayCueDiameter
            visible: opacity > 0
            symbol: "play.fill"
            glyphSize: Theme.videoPlayCueGlyph

            HoverFade {
                target: playCue
                shown: hoverHandler.hovered
            }
        }

        ContinuousRectangle {
            anchors.fill: parent
            anchors.margins: -Theme.videoPosterSelectionOutset
            radius: Theme.videoPosterRadius + Theme.videoPosterSelectionOutset
            color: "transparent"
            border.width: Theme.videoPosterSelectionWidth
            border.color: Theme.accent
            visible: card.selected
        }
    }

    StyledLabel {
        id: titleText

        anchors.top: artwork.bottom
        anchors.topMargin: Theme.videoPosterTitleSpacing
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.videoPosterTextInset
        anchors.rightMargin: Theme.videoPosterTextInset
        text: card.displayTitle
        textStyle: Theme.calloutFont
        weight: Theme.weightSemibold
        wrapMode: Text.Wrap
        maximumLineCount: 2
    }

    Row {
        id: locationText

        anchors.top: titleText.bottom
        anchors.topMargin: Theme.videoPosterLineSpacing
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Theme.videoPosterTextInset
        anchors.rightMargin: Theme.videoPosterTextInset
        spacing: Theme.videoMetaSpacing
        clip: true

        StyledLabel {
            text: card.rowData ? card.rowData.parentFolder : ""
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
            text: card.rowData ? card.rowData.sizeText : ""
            textStyle: Theme.captionFont
            secondary: true
        }
    }
}
