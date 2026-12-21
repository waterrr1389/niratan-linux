// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Niratan

Item {
    id: controls

    objectName: "readerBottomControls"

    required property SasayakiViewModel player
    required property bool sasayakiEnabled
    required property bool pausedByLookup
    // Whether the page shows the overlay; visibility follows it with the
    // motion.
    property bool shown: true

    signal toolRequested(string tool)

    visible: shown || reveal.progress > 0
    enabled: shown
    opacity: Math.min(1, reveal.progress)
    transform: RevealTranslate {
        id: reveal

        shown: controls.shown
        distance: Theme.readerChromeSlide
        enterPreset: Spring.Smooth
        exitPreset: Spring.Smooth
    }
    signal sasayakiToggleRequested()

    readonly property bool showsStatistics: ReaderViewModel.statisticsText.length > 0
    readonly property bool showsProgress: !ReaderViewModel.showProgressTop
                                          && ReaderViewModel.progressText.length > 0

    Column {
        id: bottomInfo

        objectName: "readerBottomInfo"

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.readerToolInsetBottom
        spacing: Theme.readerInfoLineSpacing
        visible: controls.showsStatistics || controls.showsProgress

        StyledLabel {
            objectName: "readerStatisticsLine"
            visible: controls.showsStatistics
            text: ReaderViewModel.statisticsText
            horizontalAlignment: Text.AlignHCenter
            color: ReaderViewModel.usesCustomInfoColor ? ReaderViewModel.infoColor
                                                       : Theme.pageTextSecondary
            textStyle: Theme.captionFont
            monospacedDigits: true
        }

        StyledLabel {
            objectName: "readerBottomProgress"
            visible: controls.showsProgress
            text: ReaderViewModel.progressText
            horizontalAlignment: Text.AlignHCenter
            color: ReaderViewModel.usesCustomInfoColor ? ReaderViewModel.infoColor
                                                       : Theme.pageTextSecondary
            textStyle: Theme.captionFont
            monospacedDigits: true
        }
    }

    RowLayout {
        anchors.left: parent.left
        anchors.leftMargin: Theme.readerToolInsetTrailing
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.readerToolInsetBottom
        spacing: Theme.readerToolSpacing

        ChipButton {
            objectName: "readerBackButton"
            visible: ReaderViewModel.backTarget >= 0
            Layout.preferredHeight: Theme.readerToolDiameter
            glyph: "arrow.counterclockwise"
            text: ReaderViewModel.backTargetText
            onClicked: ReaderViewModel.navigateBackwards()
        }
    }

    RowLayout {
        anchors.right: parent.right
        anchors.rightMargin: Theme.readerToolInsetTrailing
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.readerToolInsetBottom
        spacing: Theme.readerToolSpacing

        ChipButton {
            objectName: "readerForwardButton"
            visible: ReaderViewModel.forwardTarget >= 0
            Layout.preferredHeight: Theme.readerToolDiameter
            glyph: "arrow.clockwise"
            glyphAfterText: true
            text: ReaderViewModel.forwardTargetText
            onClicked: ReaderViewModel.navigateForwards()
        }

        IconButton {
            objectName: "readerTrackingButton"
            visible: ReaderViewModel.statisticsEnabled && ReaderViewModel.showStatisticsToggle
            icon: ReaderViewModel.tracking ? "timer" : "chart.xyaxis.line"
            diameter: Theme.readerToolDiameter
            iconSize: Theme.readerToolGlyph
            accessibleName: ReaderViewModel.tracking ? qsTr("Pause Tracking")
                                                     : qsTr("Start Tracking")
            onClicked: ReaderViewModel.toggleTracking()
        }

        IconButton {
            objectName: "readerPlaybackButton"
            visible: controls.sasayakiEnabled && ReaderViewModel.showSasayakiToggle
                     && controls.player.hasAudio
            icon: controls.player.playing || controls.pausedByLookup ? "pause.fill" : "waveform"
            diameter: Theme.readerToolDiameter
            iconSize: Theme.readerToolGlyph
            accessibleName: controls.player.playing || controls.pausedByLookup
                            ? qsTr("Pause Sasayaki") : qsTr("Play Sasayaki")
            onClicked: controls.sasayakiToggleRequested()
        }

        IconButton {
            objectName: "readerGoToButton"
            icon: "list.bullet"
            diameter: Theme.readerToolDiameter
            iconSize: Theme.readerToolGlyph
            accessibleName: qsTr("Go to")
            ToolTip.visible: hovered
            ToolTip.text: accessibleName
            onClicked: controls.toolRequested("goTo")
        }

        IconButton {
            objectName: "readerAppearanceButton"
            icon: "paintpalette"
            diameter: Theme.readerToolDiameter
            iconSize: Theme.readerToolGlyph
            accessibleName: qsTr("Appearance")
            ToolTip.visible: hovered
            ToolTip.text: accessibleName
            onClicked: controls.toolRequested("appearance")
        }

        IconButton {
            objectName: "readerStatisticsButton"
            visible: ReaderViewModel.statisticsEnabled
            icon: "chart.bar.xaxis"
            diameter: Theme.readerToolDiameter
            iconSize: Theme.readerToolGlyph
            accessibleName: qsTr("Statistics")
            ToolTip.visible: hovered
            ToolTip.text: accessibleName
            onClicked: controls.toolRequested("statistics")
        }

        IconButton {
            objectName: "readerGalleryButton"
            visible: ReaderViewModel.hasBook
            icon: "photo.on.rectangle"
            diameter: Theme.readerToolDiameter
            iconSize: Theme.readerToolGlyph
            accessibleName: qsTr("Gallery")
            ToolTip.visible: hovered
            ToolTip.text: accessibleName
            onClicked: controls.toolRequested("gallery")
        }

        IconButton {
            objectName: "readerSasayakiButton"
            visible: controls.sasayakiEnabled && ReaderViewModel.hasBook
            icon: "headphones"
            diameter: Theme.readerToolDiameter
            iconSize: Theme.readerToolGlyph
            accessibleName: qsTr("Sasayaki")
            ToolTip.visible: hovered
            ToolTip.text: accessibleName
            onClicked: controls.toolRequested("sasayaki")
        }
    }
}
