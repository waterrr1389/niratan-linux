// SPDX-License-Identifier: GPL-3.0-or-later
//
// One book of the shelf grid, following Features/Bookshelf/BookView.swift
// `ShelfBookCard`, `ShelfCoverFrame` and `ShelfProgressStrip`, and
// BookshelfLayout's sizes. The card is `coverWidth` wide: a glass frame with
// a 7 px corner radius, a 3 px padding, a hairline and a soft shadow holds the
// cover at the 0.709 aspect with a 6 px corner radius, and the progress strip
// under it (a 3 px secondary capsule track and fill with the percentage in
// 9 px medium tabular digits). The title follows in 16 px, or 13 px below a
// 140 px cover, on at most two lines in a 40 px tall box.
//
// A finished book (progress at least 0.999) carries a grey filled check at the
// cover's bottom trailing corner; while selecting, a chosen book carries the
// accent check at the top trailing corner instead. A book without a cover
// shows the grey placeholder.
// BookView.shelfDragAppearance lifts the dragged book. Its target scale and
// outline are left out: the outline sat on the book just pushed aside, which
// read as the wrong book being dragged. A hovered book lifts a little less,
// with part of the drag shadow, and a pressed one sinks (CardLift); none of
// this moves the cell the grid hit-tests.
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

    // ShelfBookCard's soft shadow under the frame, and the deeper one
    // shelfDragAppearance adds while the book is dragged (part of it while
    // hovered).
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

    Rectangle {
        id: frame

        width: card.coverWidth
        height: Theme.bookFrameHeight(card.coverImageHeight)
        radius: Theme.bookFrameRadius
        color: Theme.cardBackground

        Rectangle {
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
            // The mask stops at the frame's edge.
            maskWidth: Theme.bookFrameInset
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
        Rectangle {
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
        // SF's line height, so two lines fit the title box as in Swift.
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
