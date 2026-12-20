// SPDX-License-Identifier: GPL-3.0-or-later
//
// The reader's top information overlay, following
// NativeMac/NativeReaderView.swift `nativeTopInfoOverlay`: the book title on
// one centred line with middle truncation in the headline style, and below it
// the top progress line at 12 px with tabular digits, 2 px apart, 10 from the
// top and never closer than 96 to either side. It is text only, so it never
// takes a tap from the chapter.
//
// Bare text would sit directly on vertical body text, so it is drawn on the
// solid capsule surface used by the other reader controls.
//
// The page says whether it shows (`shown`); it fades and slides up toward the
// top edge as it hides and back down as it shows.

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

Item {
    id: topInfo

    objectName: "readerTopInfo"

    // Whether the page shows the overlay; visibility follows it with the
    // motion.
    property bool shown: true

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
        enterPreset: Spring.Smooth
        exitPreset: Spring.Smooth
    }

    GlassCapsule {
        anchors.fill: parent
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
