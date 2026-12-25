// SPDX-License-Identifier: GPL-3.0-or-later
//
// Drawn on a capsule because bare text would sit directly on vertical body
// text. It is text only, so it never takes a tap from the chapter.

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

Item {
    id: topInfo

    objectName: "readerTopInfo"

    // Whether the page shows the overlay; visibility follows it with the
    // motion.
    property bool shown: true
    // The chapter beneath, for the glass.
    property alias backdrop: plate.backdrop

    readonly property bool showsProgress: ReaderViewModel.showProgressTop
                                          && ReaderViewModel.progressText.length > 0
    readonly property real maximumWidth: parent.width - Theme.readerInfoSideInsets

    anchors.top: parent.top
    anchors.topMargin: Theme.readerInfoTopInset
    anchors.horizontalCenter: parent.horizontalCenter
    readonly property real naturalWidth: Math.max(title.visible ? title.implicitWidth : 0,
                                                  progress.visible ? progress.implicitWidth : 0)

    width: Math.min(naturalWidth + Theme.readerInfoCapsulePaddingsHorizontal,
                    maximumWidth)
    height: lines.implicitHeight + Theme.readerInfoCapsulePaddingsVertical
    visible: shown || reveal.progress > 0
    enabled: shown
    opacity: Math.min(1, reveal.progress)
    transform: RevealTranslate {
        id: reveal

        shown: topInfo.shown
        distance: -Theme.readerChromeSlide
    }

    GlassPlate {
        id: plate

        anchors.fill: parent
        textHeavy: true
        radius: height / 2
        color: Theme.cardBackground
        border.width: Theme.cardBorderWidth
        border.color: Theme.cardStroke
    }

    Column {
        id: lines

        anchors.centerIn: parent
        width: topInfo.width - Theme.readerInfoCapsulePaddingsHorizontal
        spacing: Theme.sourceListRowSpacing

        StyledLabel {
            id: title

            objectName: "readerTopTitle"
            width: parent.width
            visible: ReaderViewModel.showTitle
            text: ReaderViewModel.title
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideMiddle
            maximumLineCount: 1
            color: ReaderViewModel.usesCustomInfoColor ? ReaderViewModel.infoColor
                                                       : Theme.textPrimary
            textStyle: Theme.headlineFont
        }

        StyledLabel {
            id: progress

            objectName: "readerTopProgress"
            width: parent.width
            visible: topInfo.showsProgress
            text: ReaderViewModel.progressText
            horizontalAlignment: Text.AlignHCenter
            color: ReaderViewModel.usesCustomInfoColor ? ReaderViewModel.infoColor
                                                       : Theme.textSecondary
            textStyle: Theme.subheadlineFont
            monospacedDigits: true
        }
    }
}
