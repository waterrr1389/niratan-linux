// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Niratan

// The buttons at either side share one plate while it is glass; without it each
// button is a solid circle of its own.
Item {
    id: controls

    objectName: "readerBottomControls"

    required property SasayakiViewModel player
    required property bool sasayakiEnabled
    required property bool pausedByLookup
    // Whether the page shows the overlay; visibility follows it with the
    // motion.
    property bool shown: true
    // The page's open panel, by the name toolRequested gives it.
    property string activeTool
    // The chapter beneath, for the glass.
    property Item backdrop: null

    signal toolRequested(string tool)

    visible: shown || reveal.progress > 0
    enabled: shown
    opacity: Math.min(1, reveal.progress)
    transform: RevealTranslate {
        id: reveal

        shown: controls.shown
        distance: Theme.readerChromeSlide
    }
    signal sasayakiToggleRequested()

    readonly property bool showsStatistics: ReaderViewModel.statisticsText.length > 0
    readonly property bool showsProgress: !ReaderViewModel.showProgressTop
                                          && ReaderViewModel.progressText.length > 0

    component GroupPlate: GlassPlate {
        id: plate

        required property Item group

        x: plate.group.x - Theme.readerToolGroupPadding
        y: plate.group.y - Theme.readerToolGroupPadding
        width: plate.group.width + 2 * Theme.readerToolGroupPadding
        height: plate.group.height + 2 * Theme.readerToolGroupPadding
        visible: plate.onGlass && plate.group.width > 0
        backdrop: controls.backdrop
        // Clear glass would show pieces of the chapter's characters among
        // the glyphs.
        textHeavy: true
        radius: height / 2
    }

    GroupPlate {
        id: leadingPlate

        group: leadingTools
    }

    GroupPlate {
        id: trailingPlate

        group: trailingTools
    }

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
        id: leadingTools

        anchors.left: parent.left
        anchors.leftMargin: Theme.readerToolInsetTrailing
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.readerToolInsetBottom
        spacing: Theme.readerToolSpacing

        ChipButton {
            objectName: "readerBackButton"
            floating: true
            onGlass: leadingPlate.onGlass
            visible: ReaderViewModel.backTarget >= 0
            Layout.preferredHeight: Theme.readerToolDiameter
            glyph: "arrow.counterclockwise"
            text: ReaderViewModel.backTargetText
            onClicked: ReaderViewModel.navigateBackwards()
        }
    }

    RowLayout {
        id: trailingTools

        anchors.right: parent.right
        anchors.rightMargin: Theme.readerToolInsetTrailing
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.readerToolInsetBottom
        spacing: Theme.readerToolSpacing

        ChipButton {
            objectName: "readerForwardButton"
            floating: true
            onGlass: trailingPlate.onGlass
            visible: ReaderViewModel.forwardTarget >= 0
            Layout.preferredHeight: Theme.readerToolDiameter
            glyph: "arrow.clockwise"
            glyphAfterText: true
            text: ReaderViewModel.forwardTargetText
            onClicked: ReaderViewModel.navigateForwards()
        }

        IconButton {
            objectName: "readerTrackingButton"
            active: ReaderViewModel.tracking
            onGlass: trailingPlate.onGlass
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
            onGlass: trailingPlate.onGlass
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
            active: controls.activeTool === "goTo"
            onGlass: trailingPlate.onGlass
            icon: "list.bullet"
            diameter: Theme.readerToolDiameter
            iconSize: Theme.readerToolGlyph
            accessibleName: qsTr("Go to")
            onClicked: controls.toolRequested("goTo")
        }

        IconButton {
            objectName: "readerAppearanceButton"
            active: controls.activeTool === "appearance"
            onGlass: trailingPlate.onGlass
            icon: "paintpalette"
            diameter: Theme.readerToolDiameter
            iconSize: Theme.readerToolGlyph
            accessibleName: qsTr("Appearance")
            onClicked: controls.toolRequested("appearance")
        }

        IconButton {
            objectName: "readerStatisticsButton"
            active: controls.activeTool === "statistics"
            onGlass: trailingPlate.onGlass
            visible: ReaderViewModel.statisticsEnabled
            icon: "chart.bar.xaxis"
            diameter: Theme.readerToolDiameter
            iconSize: Theme.readerToolGlyph
            accessibleName: qsTr("Statistics")
            onClicked: controls.toolRequested("statistics")
        }

        IconButton {
            objectName: "readerGalleryButton"
            active: controls.activeTool === "gallery"
            onGlass: trailingPlate.onGlass
            visible: ReaderViewModel.hasBook
            icon: "photo.on.rectangle"
            diameter: Theme.readerToolDiameter
            iconSize: Theme.readerToolGlyph
            accessibleName: qsTr("Gallery")
            onClicked: controls.toolRequested("gallery")
        }

        IconButton {
            objectName: "readerSasayakiButton"
            active: controls.activeTool === "sasayaki"
            onGlass: trailingPlate.onGlass
            visible: controls.sasayakiEnabled && ReaderViewModel.hasBook
            icon: "headphones"
            diameter: Theme.readerToolDiameter
            iconSize: Theme.readerToolGlyph
            accessibleName: qsTr("Sasayaki")
            onClicked: controls.toolRequested("sasayaki")
        }
    }
}
