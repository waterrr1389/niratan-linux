// SPDX-License-Identifier: GPL-3.0-or-later
//
// Playback chrome in two layouts: "floating" is the bottom-centred panel with
// the progress strip above the control row, "compactBottom" spans the stage
// with the timeline above one row on a black scrim. Both rows keep the episode
// group in the middle, with volume, opening and capturing on its left and
// playback options and the views on its right. While hidden the bar ignores
// pointer input, so the stage keeps its click and double-click handlers.
// Density follows the bar's own width and decides which buttons show.
//
// The bar owns no playback state: the page supplies the snapshot through
// properties and receives intents as signals. `trackWidth` is the timeline's
// drawable width for mapping a stage x to a time; `barHoverChanged`,
// `speedPanelHoverChanged` and `timelinePreviewActive` let the page suspend
// its auto-hide.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import Niratan

Item {
    id: bar

    objectName: "videoControlBar"

    property string layoutMode: "floating"
    // The stage width; chromeSize() shrinks the floating bar inside it.
    property real availableWidth: 0
    property bool videoFileSet: false
    property bool chromeShown: false
    property bool isPlaying: false
    property bool isMuted: false
    property real volume: 100
    property real currentTime: 0
    property real duration: 0
    property real speed: 1
    property bool scrubbing: false
    property real scrubTime: 0
    property bool canMine: false
    property bool studyOpen: false
    property bool isFullScreen: false
    property bool speedPanelOpen: false
    property bool inspectorOpen: false
    property bool previousEnabled: false
    property bool nextEnabled: false
    property bool gapFastForwardEnabled: false
    property bool canSaveScreenshot: false
    // A secondary subtitle track is selected, and whether it is shown.
    property bool secondarySubtitleSelected: false
    property bool secondarySubtitleVisible: true
    property var chapters: []
    // The picture under the floating bar, where it may be glass.
    property Item picture: null
    readonly property bool onGlass: surface.onGlass
    readonly property color ink: surface.ink

    readonly property bool compactLayout: bar.layoutMode === "compactBottom"
    readonly property real chromeWidth: bar.compactLayout
        ? Math.max(0, bar.availableWidth)
        : Math.min(Theme.chromeFloatingMaxWidth,
                   Math.max(1, bar.availableWidth - Theme.chromeFloatingSideInset))
    readonly property string density: {
        const fullThreshold = bar.compactLayout ? Theme.chromeCompactFullWidth
                                                : Theme.chromeFloatingFullWidth
        if (bar.chromeWidth >= fullThreshold)
            return "full"
        if (bar.chromeWidth >= Theme.chromeCondensedWidth)
            return "condensed"
        return "minimal"
    }
    readonly property bool interactive: bar.videoFileSet && bar.chromeShown
    readonly property bool timelinePreviewActive: progress.timelinePreviewActive
    readonly property real activeTime: bar.scrubbing ? bar.scrubTime : bar.currentTime
    readonly property real trackWidth: progress.timelineWidth
    readonly property string compactTimeText: bar.formatTime(bar.activeTime)
        + " / " + bar.formatTime(bar.duration)

    width: chromeWidth
    height: bar.compactLayout ? Theme.chromeCompactHeight : Theme.chromeFloatingHeight
    // The fade and the rise from the bottom edge. The rise is a transform so
    // the bar's y, which the page reads for the subtitle inset and the
    // Inspector's room, never moves.
    opacity: Math.min(1, barReveal.progress)
    visible: bar.interactive || barReveal.progress > 0
    transform: RevealTranslate {
        id: barReveal

        shown: bar.interactive
        distance: Theme.playerChromeRise
    }

    signal togglePlaybackRequested()
    signal previousRequested()
    signal nextRequested()
    signal seekRequested(real seconds)
    signal scrubStarted(real seconds)
    signal scrubUpdated(real seconds)
    signal scrubFinished(real seconds)
    signal volumeChangeRequested(real value)
    signal toggleMuteRequested()
    signal speedChangeRequested(real value)
    signal speedPanelToggleRequested()
    signal speedPanelCloseRequested()
    signal toggleStudyRequested()
    signal openVideoRequested()
    signal mineSubtitleRequested()
    signal toggleInspectorRequested()
    signal toggleFullScreenRequested()
    signal toggleGapFastForwardRequested()
    signal saveScreenshotRequested()
    signal toggleSecondarySubtitlesRequested()
    signal barHoverChanged(bool hovered)
    signal speedPanelHoverChanged(bool hovered)

    onDensityChanged: {
        if (bar.density === "minimal" && bar.speedPanelOpen)
            bar.speedPanelCloseRequested()
    }

    function clearTimelinePreview() {
        progress.clearTimelinePreview()
    }

    function formatTime(seconds) {
        return PlayerKeys.formatTime(seconds)
    }

    function speedLabel(value) {
        return PlayerSpeed.label(value) + "×"
    }

    function normalizedSpeed(value) {
        return PlayerSpeed.normalized(value)
    }

    // The floating bar takes every click on its padding and gaps; the compact
    // scrim does not hit-test, so there the stage still gets those beside the
    // control groups. During the
    // fade-out the bar swallows all clicks in both layouts.
    InputShield {
        enabled: !bar.interactive || !bar.compactLayout
    }

    HoverHandler {
        onHoveredChanged: bar.barHoverChanged(hovered)
    }

    GlassPlate {
        id: surface

        anchors.fill: parent
        visible: !bar.compactLayout
        backdrop: bar.compactLayout ? null : bar.picture
        mayDrop: true
        appearing: barReveal.progress < 1
        radius: Theme.chromeFloatingRadius
        color: Theme.floatingBackground
        border.width: Theme.cardBorderWidth
        border.color: Theme.floatingStroke

        // The glass arrives as a drop and settles.
        Spring on form {
            to: bar.interactive ? 1 : 0
            preset: Spring.Bouncy
        }

        Spring on pressStrength {
            to: glassPress.active ? 1 : 0
            preset: glassPress.active ? Spring.Snappy : Spring.Bouncy
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: parent.height + Theme.chromeScrimOverhang
        visible: bar.compactLayout
        gradient: Gradient {
            GradientStop {
                position: 0.0
                color: Theme.chromeScrimClear
            }
            GradientStop {
                position: Theme.chromeScrimMidStop
                color: Theme.chromeScrimMid
            }
            GradientStop {
                position: 1.0
                color: Theme.chromeScrimEdge
            }
        }
    }

    Column {
        id: layoutColumn

        anchors.fill: parent
        anchors.leftMargin: bar.compactLayout ? Theme.chromeCompactInset : Theme.chromeFloatingInset
        anchors.rightMargin: bar.compactLayout ? Theme.chromeCompactInset : Theme.chromeFloatingInset
        anchors.topMargin: bar.compactLayout ? 0 : Theme.chromeFloatingTopInset
        anchors.bottomMargin: bar.compactLayout ? Theme.chromeCompactBottomInset
                                                : Theme.chromeFloatingBottomInset
        spacing: bar.compactLayout ? Theme.chromeCompactRowSpacing : Theme.chromeFloatingRowSpacing

        VideoProgressStrip {
            id: progress

            width: layoutColumn.width
            height: Theme.timelineHitHeight
            showLabels: !bar.compactLayout
            onOverlay: bar.compactLayout
            onGlass: bar.onGlass
            ink: bar.ink
            currentTime: bar.currentTime
            duration: bar.duration
            scrubbing: bar.scrubbing
            scrubTime: bar.scrubTime
            emphasized: false
            chapters: bar.chapters
            onSeekRequested: function (seconds) {
                bar.seekRequested(seconds)
            }
            onScrubStarted: function (seconds) {
                bar.scrubStarted(seconds)
            }
            onScrubUpdated: function (seconds) {
                bar.scrubUpdated(seconds)
            }
            onScrubFinished: function (seconds) {
                bar.scrubFinished(seconds)
            }
        }

        Item {
            id: controlRow

            // The most buttons "condensed" shows, and the gaps between them.
            readonly property real condensedButtonsWidth: 5 * Theme.chromeToolDiameter
                + Theme.speedPillWidth + 2 * Theme.chromeButtonDiameter + Theme.chromePlayDiameter
            readonly property int condensedGaps: 7
            // The gaps close up where the narrowest condensed row needs it.
            readonly property real toolSpacing: bar.density === "condensed"
                ? Math.min(Theme.chromeToolSpacing,
                           Math.floor((width - condensedButtonsWidth) / condensedGaps))
                : Theme.chromeToolSpacing
            // Room for the secondary subtitle button is kept while it is
            // hidden, so the episode group stays put when it appears.
            readonly property real hiddenToolWidth:
                bar.density === "minimal" || bar.secondarySubtitleSelected
                ? 0 : Theme.chromeToolDiameter + toolSpacing
            readonly property real centredX: Math.round((width - transport.width) / 2)

            width: layoutColumn.width
            height: Theme.chromePlayDiameter

            // A disabled button passes its click on, so each group takes what
            // its buttons do not; the gaps between the groups stay open.
            InputShield {
                anchors.fill: leadingTools
            }
            InputShield {
                anchors.fill: transport
            }
            InputShield {
                anchors.fill: trailingTools
            }

            Row {
                id: leadingTools

                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                spacing: controlRow.toolSpacing

                VideoVolumeControl {
                    id: volumeControl

                    anchors.verticalCenter: parent.verticalCenter
                    visible: bar.density === "full"
                    onOverlay: bar.compactLayout
                    onGlass: bar.onGlass
                    ink: bar.ink
                    isMuted: bar.isMuted
                    volume: bar.volume
                    onToggleMuteRequested: bar.toggleMuteRequested()
                    onVolumeChangeRequested: function (value) {
                        bar.volumeChangeRequested(value)
                    }
                }

                // Shown only where it leaves the episode group in the middle.
                StyledLabel {
                    id: compactTime

                    objectName: "compactTime"
                    anchors.verticalCenter: parent.verticalCenter
                    leftPadding: Theme.spacingXs
                    rightPadding: Theme.spacingXs
                    visible: bar.compactLayout && bar.density === "full"
                        && volumeControl.width + implicitWidth + captureTools.width
                           + 3 * controlRow.toolSpacing <= controlRow.centredX
                    text: bar.compactTimeText
                    textStyle: Theme.subheadlineFont
                    monospacedDigits: true
                    color: Theme.overlayForeground
                    opacity: Theme.chromeOverlayTextOpacity
                }

                Row {
                    id: captureTools

                    anchors.verticalCenter: parent.verticalCenter
                    spacing: controlRow.toolSpacing

                    BarButton {
                        objectName: "openVideoButton"
                        tip: qsTr("Open Video")
                        symbol: "film"
                        visible: bar.density !== "minimal"
                        onClicked: bar.openVideoRequested()
                    }

                    BarButton {
                        objectName: "mineSubtitleButton"
                        tip: qsTr("Mine Current Subtitle")
                        symbol: "tray.and.arrow.down"
                        visible: bar.density === "full"
                        enabled: bar.canMine
                        onClicked: bar.mineSubtitleRequested()
                    }

                    BarButton {
                        objectName: "miningHistoryButton"
                        tip: qsTr("Mining History")
                        symbol: "clock.arrow.circlepath"
                        active: bar.studyOpen
                        visible: bar.density === "full"
                        onClicked: bar.toggleStudyRequested()
                    }

                    BarButton {
                        objectName: "screenshotButton"
                        tip: qsTr("Save Clean Screenshot")
                        symbol: "camera"
                        enabled: bar.canSaveScreenshot
                        onClicked: bar.saveScreenshotRequested()
                    }
                }
            }

            // Centred; where the right side needs more than its half, the
            // group moves left just enough to clear it.
            VideoTransportControls {
                id: transport

                x: Math.min(controlRow.centredX,
                            trailingTools.x - controlRow.hiddenToolWidth
                            - controlRow.toolSpacing - width)
                anchors.verticalCenter: parent.verticalCenter
                spacing: bar.compactLayout ? Math.min(Theme.spacingXs, controlRow.toolSpacing)
                    : bar.density === "condensed" ? controlRow.toolSpacing
                                                  : Theme.chromeClusterSpacing
                isPlaying: bar.isPlaying
                onGlass: bar.onGlass
                ink: bar.ink
                previousEnabled: bar.previousEnabled
                nextEnabled: bar.nextEnabled
                onTogglePlaybackRequested: bar.togglePlaybackRequested()
                onPreviousRequested: bar.previousRequested()
                onNextRequested: bar.nextRequested()
            }

            Row {
                id: trailingTools

                objectName: "videoUtilityControls"
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: controlRow.toolSpacing

                Button {
                    id: speedPill

                    // As a ChromeButton that is active on glass.
                    readonly property bool chosen: bar.speedPanelOpen && bar.onGlass

                    objectName: "speedButton"
                    anchors.verticalCenter: parent.verticalCenter
                    visible: bar.density !== "minimal"
                    implicitWidth: Theme.speedPillWidth
                    implicitHeight: Theme.speedPillHeight
                    padding: 0
                    horizontalPadding: 0
                    focusPolicy: Qt.NoFocus
                    text: bar.speedLabel(bar.speed)
                    onClicked: bar.speedPanelToggleRequested()

                    ToolTip.visible: speedPill.hovered
                    ToolTip.text: qsTr("Playback Speed")
                    ToolTip.delay: Theme.tooltipDelay
                    Accessible.name: qsTr("Playback Speed")

                    contentItem: StyledLabel {
                        text: speedPill.text
                        textStyle: Theme.calloutFont
                        weight: Theme.weightSemibold
                        monospacedDigits: true
                        color: bar.compactLayout ? Theme.overlayForeground
                             : speedPill.chosen ? Theme.chosenInk(bar.ink) : bar.ink
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }

                    background: ContinuousRectangle {
                        radius: Theme.capsuleRadius(height)
                        color: bar.speedPanelOpen && !speedPill.chosen
                            ? surface.ringColor
                            : bar.compactLayout ? Theme.chromeScrimControl
                            : bar.onGlass ? "transparent" : Theme.floatingBackground
                        border.width: speedPill.chosen ? 0 : Theme.cardBorderWidth
                        border.color: surface.ringColor
                    }
                }

                BarButton {
                    objectName: "gapFastForwardButton"
                    tip: qsTr("Fast-forward Subtitle Gaps")
                    symbol: bar.onGlass ? "forward" : "forward.fill"
                    active: bar.gapFastForwardEnabled
                    visible: bar.density === "full"
                    onClicked: bar.toggleGapFastForwardRequested()
                }

                BarButton {
                    objectName: "secondarySubtitlesButton"
                    tip: qsTr("Show Secondary Subtitles")
                    symbol: "character.book.closed.ja"
                    active: bar.secondarySubtitleVisible
                    visible: bar.secondarySubtitleSelected && bar.density !== "minimal"
                    onClicked: bar.toggleSecondarySubtitlesRequested()
                }

                BarButton {
                    objectName: "inspectorButton"
                    tip: qsTr("Inspector")
                    symbol: "sidebar.trailing"
                    glyphName: "inspectorGlyph"
                    active: bar.inspectorOpen
                    visible: bar.density !== "minimal"
                    onClicked: bar.toggleInspectorRequested()
                }

                BarButton {
                    objectName: "fullScreenButton"
                    tip: qsTr("Toggle Full Screen")
                    symbol: bar.isFullScreen ? "arrows-in" : "arrows-out"
                    glyphName: "fullScreenIcon"
                    onClicked: bar.toggleFullScreenRequested()
                }
            }
        }
    }

    // Over the controls, so that it sees every press before one of them takes
    // it; a PointHandler only watches.
    Item {
        anchors.fill: parent
        visible: bar.onGlass

        PointHandler {
            id: glassPress

            onPointChanged: {
                if (glassPress.active)
                    surface.press = glassPress.point.position
            }
        }
    }

    component BarButton: ChromeButton {
        diameter: Theme.chromeToolDiameter
        onGlass: bar.onGlass
        ink: bar.ink
    }

    // Rises a few px toward the speed pill and sinks back on close. While it
    // fades out it takes no input and reports no hover, as when it vanished
    // at once.
    VideoSpeedPanel {
        id: speedPanel

        backdrop: bar.picture
        opacity: Math.min(1, speedPanelReveal.progress)
        visible: bar.speedPanelOpen || speedPanelReveal.progress > 0
        transform: RevealTranslate {
            id: speedPanelReveal

            shown: bar.speedPanelOpen
            distance: Theme.playerPopoverRise
        }
        // Centred over the speed pill, inside the bar's ends.
        readonly property real sideInset: bar.compactLayout ? Theme.chromeCompactInset
                                                            : Theme.spacingSm
        x: Math.round(Math.min(bar.width - width - sideInset,
                               Math.max(sideInset,
                                        layoutColumn.x + trailingTools.x + speedPill.x
                                        + (speedPill.width - width) / 2)))
        anchors.bottom: parent.top
        anchors.bottomMargin: Theme.spacingSm
        speed: bar.speed
        onSpeedChangeRequested: function (value) {
            bar.speedChangeRequested(value)
        }

        HoverHandler {
            id: speedPanelHover

            enabled: bar.speedPanelOpen
            onHoveredChanged: bar.speedPanelHoverChanged(hovered)
        }

        // Over the panel's content, so a closing panel lets nothing through
        // to its controls or to what lies beneath it.
        InputShield {
            z: 1
            enabled: !bar.speedPanelOpen
        }
    }
}
