// SPDX-License-Identifier: GPL-3.0-or-later
//
// The dragged book has no target scale or outline: an outline would sit on the
// book just pushed aside and read as the wrong book being dragged. Hover, press
// and drag motion never moves the cell the grid hit-tests.
import QtQuick
import QtQuick.Effects
import Niratan

Item {
    id: card

    property string title
    property url cover
    property real progress: 0
    property string percent
    property bool finished: false
    property bool chosen: false
    property real coverWidth: Theme.bookCoverDefaultWidth
    property bool dragSource: false

    signal clicked()
    signal contextMenuRequested()

    readonly property real coverImageWidth: card.coverWidth - 2 * Theme.bookFrameInset
    readonly property real coverImageHeight: Math.round(card.coverImageWidth / Theme.bookCoverAspect)
    readonly property bool compact: card.coverWidth < Theme.bookCompactWidth

    width: card.coverWidth
    height: frame.height + Theme.bookTitleSpacing + Theme.bookTitleHeight
    y: lift.offset
    scale: lift.cardScale

    CardLift {
        id: lift

        hovered: hoverHandler.hovered
        pressed: leftTap.pressed
        dragged: card.dragSource
        hoverLift: Theme.cardHoverLift
        hoverScale: Theme.cardHoverScale
        hoverShadow: Theme.cardHoverShadow
        pressScale: Theme.cardPressScale
        dragLift: Theme.bookDragLift
        dragScale: Theme.bookDragSourceScale
    }

    HoverHandler {
        id: hoverHandler
    }

    Accessible.role: Accessible.Button
    Accessible.name: card.title

    // The frame's soft shadow, deeper while dragged (partly while hovered).
    RectangularShadow {
        anchors.fill: frame
        radius: frame.radius
        blur: Theme.bookShadowBlur
        color: Theme.bookShadow
    }

    RectangularShadow {
        anchors.fill: frame
        radius: frame.radius
        blur: Theme.bookDragShadowBlur
        color: Theme.bookDragShadow
        opacity: lift.shadow
        visible: opacity > 0
    }

    ContinuousRectangle {
        id: frame

        width: card.coverWidth
        height: Theme.bookFrameHeight(card.coverImageHeight)
        radius: Theme.bookFrameRadius
        color: Theme.cardBackground

        ContinuousRectangle {
            x: Theme.bookFrameInset
            y: Theme.bookFrameInset
            width: card.coverImageWidth
            height: card.coverImageHeight
            radius: Theme.bookCoverRadius
            color: Theme.trackBackground
            visible: coverImage.status !== Image.Ready
        }

        RoundedImage {
            id: coverImage

            x: Theme.bookFrameInset
            y: Theme.bookFrameInset
            width: card.coverImageWidth
            height: card.coverImageHeight
            radius: Theme.bookCoverRadius
            maskColor: frame.color
            source: card.cover
            fillMode: Image.PreserveAspectCrop
            sourceSize.width: 2 * width
            sourceSize.height: 2 * height
            visible: card.cover.toString().length > 0
        }

        CheckBadge {
            anchors.right: coverImage.right
            anchors.bottom: coverImage.bottom
            anchors.margins: Theme.bookBadgeInset
            visible: card.finished && !card.chosen
            tint: Theme.systemGray
        }

        CheckBadge {
            anchors.right: coverImage.right
            anchors.top: coverImage.top
            anchors.margins: Theme.bookBadgeInset
            visible: card.chosen
            tint: Theme.accent
        }

        Row {
            x: Theme.bookStripInset
            y: card.coverImageHeight + 2 * Theme.bookFrameInset
            width: Theme.bookStripWidth(card.coverImageWidth)
            height: Theme.bookStripHeight
            spacing: Theme.videoMetaSpacing

            ProgressTrack {
                width: parent.width - percentText.width - parent.spacing
                height: Theme.bookStripTrackHeight
                anchors.verticalCenter: parent.verticalCenter
                value: card.progress
                trackColor: Theme.shelfProgressTrack
                fillColor: Theme.shelfProgressFill
            }

            StyledLabel {
                id: percentText

                anchors.verticalCenter: parent.verticalCenter
                text: card.percent + "%"
                textStyle: Theme.bookPercentFont
                secondary: true
                monospacedDigits: true
            }
        }

        // The hairline, primary at 6%, drawn over the cover's corner mask.
        ContinuousRectangle {
            anchors.fill: parent
            radius: parent.radius
            color: "transparent"
            border.width: Theme.hairlineWidth
            border.color: Theme.cardStroke
        }
    }

    StyledLabel {
        y: frame.height + Theme.bookTitleSpacing
        width: card.coverWidth
        height: Theme.bookTitleHeight
        text: card.title
        textStyle: card.compact ? Theme.calloutFont : Theme.title3Font
        // Fixed line height so two lines fit the title box.
        lineHeightMode: Text.FixedHeight
        lineHeight: card.compact ? Theme.bookCompactTitleLineHeight : Theme.bookTitleLineHeight
        maximumLineCount: 2
        wrapMode: Text.Wrap
        elide: Text.ElideRight
        verticalAlignment: Text.AlignTop
    }

    TapHandler {
        id: leftTap

        gesturePolicy: TapHandler.ReleaseWithinBounds
        onTapped: card.clicked()
    }

    TapHandler {
        gesturePolicy: TapHandler.ReleaseWithinBounds
        acceptedButtons: Qt.RightButton
        onTapped: card.contextMenuRequested()
    }
}
