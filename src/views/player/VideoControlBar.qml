// SPDX-License-Identifier: GPL-3.0-or-later
//
// Playback chrome in two layouts, following
// Features/Video/VideoControlsView.swift, with the visibility rule of
// VideoPlayerScreen.swift `shouldShowPlaybackChrome` and the fade of
// `VideoPlayerScreen+Chrome.swift`.
//
// The bar is one surface with two layouts: "floating" is the bottom-centred
// panel with the progress strip above the control row, "compactBottom" spans
// the stage with the timeline above one row on a black scrim. It is drawn only
// while `videoFileSet` and `chromeShown` hold; while hidden it ignores pointer
// input, so the stage keeps its click and double-click handlers.
//
// Density follows the bar's own width: floating is full at 680 and above,
// condensed from 390 to 679 and minimal below; compact is full at 720 and
// above, condensed from 390 to 719 and minimal below. Crossing into minimal
// closes the speed panel (`speedPanelCloseRequested`).
//
// The floating row is volume leading, the episode group centred, and the speed
// pill with the utility group trailing; the compact full row is the episode
// group, volume, the elapsed/total time, then the pill and tools. Only the
// active row is instantiated, so each control exists once.
//
// The bar owns no playback state: the page supplies the snapshot through the
// properties below and receives intents as signals. `inspectorOpen` marks the
// Inspector button active, `previousEnabled`/`nextEnabled` say whether the
// episode list has a neighbour on each side, `gapFastForwardEnabled` marks the
// subtitle gap toggle, and `canSaveScreenshot` enables Save Clean Screenshot.
// `timelinePreviewActive` reports the timeline's hover preview so the page
// keeps the chrome visible while it lingers. The bar is not a drag-to-move
// surface.
//
// `density` is "full", "condensed" or "minimal"; `interactive` is true only
// while the bar accepts pointer input; `trackWidth` is the timeline's drawable
// width for mapping a stage x to a time; `barHoverChanged` and
// `speedPanelHoverChanged` suspend the page's auto-hide while the bar or the
// speed panel is hovered. The compact full row's time label is compactTime.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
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
    property bool isPaused: true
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
    // A secondary subtitle track is selected, and whether it is shown (Linux extension).
    property bool secondarySubtitleSelected: false
    property bool secondarySubtitleVisible: true
    property var chapters: []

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

    // VideoTimeFormatter.string(from:), in PlayerKeys.
    function formatTime(seconds) {
        return PlayerKeys.formatTime(seconds)
    }

    // VideoPlaybackSpeed.label, in PlayerSpeed, with the "x" suffix the pill
    // shows.
    function speedLabel(value) {
        return PlayerSpeed.label(value) + "x"
    }

    // VideoPlaybackSpeed.normalized, in PlayerSpeed.
    function normalizedSpeed(value) {
        return PlayerSpeed.normalized(value)
    }

    // VideoControlsView: the floating bar's controlDragSurface takes every
    // click on its padding and gaps; the compact scrim does not hit-test, so
    // there the stage still gets them. During the fade-out the bar swallows
    // all clicks in both layouts.
    InputShield {
        enabled: !bar.interactive || !bar.compactLayout
    }

    HoverHandler {
        onHoveredChanged: bar.barHoverChanged(hovered)
    }

    ContinuousRectangle {
        anchors.fill: parent
        visible: !bar.compactLayout
        radius: Theme.chromeFloatingRadius
        color: Theme.floatingBackground
        border.width: Theme.cardBorderWidth
        border.color: Theme.floatingStroke
    }

    // VideoControlsView.compactBottomScrim: black 0.62 at the bottom fading
    // out 45% of the way up.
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

        Loader {
            width: layoutColumn.width
            height: Theme.chromePlayDiameter
            sourceComponent: bar.compactLayout ? compactRowComponent : floatingRowComponent
        }
    }

    Component {
        id: floatingRowComponent

        // Three clusters over the same row: volume leading, the episode group,
        // and the speed pill with the tools trailing. As in
        // primaryControlGroup's HStack, the episode group is centred while the
        // outer clusters fit beside it; when the trailing tools need more than
        // half the row, they keep their width and the group moves left.
        Item {
            id: floatingRow

            BarVolume {
                id: floatingVolume

                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
            }

            BarTransport {
                readonly property real leadingEdge: floatingVolume.visible
                    ? floatingVolume.width + Theme.spacingSm : 0
                readonly property real trailingEdge: floatingTrailing.x - Theme.spacingSm

                x: bar.density === "condensed" ? 0
                    : Math.max(leadingEdge,
                               Math.min((floatingRow.width - width) / 2, trailingEdge - width))
                anchors.verticalCenter: parent.verticalCenter
                width: implicitWidth
            }

            Row {
                id: floatingTrailing

                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: Theme.chromeClusterSpacing

                SpeedPill {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: bar.density !== "minimal"
                }

                BarUtility {
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
        }
    }

    Component {
        id: compactRowComponent

        RowLayout {
            spacing: Theme.chromeToolSpacing

            Item {
                visible: bar.density === "minimal"
                Layout.fillWidth: true
            }

            BarTransport {
                volumeLeads: false
                overlayStyle: true
            }

            BarVolume {
                overlayStyle: true
            }

            StyledLabel {
                objectName: "compactTime"
                Layout.alignment: Qt.AlignVCenter
                visible: bar.density === "full"
                text: bar.compactTimeText
                textStyle: Theme.subheadlineFont
                monospacedDigits: true
                color: Theme.overlayForeground
                opacity: Theme.chromeOverlayTextOpacity
            }

            Item {
                Layout.fillWidth: true
            }

            SpeedPill {
                visible: bar.density !== "minimal"
            }

            BarUtility {
                Layout.alignment: Qt.AlignVCenter
            }
        }
    }

    // The transport, volume and tool clusters with the bindings and intents
    // both rows share; each row adds its own placement and overlay style.
    component BarTransport: VideoTransportControls {
        // The compact row draws on the video; `onOverlay` reads as a handler
        // name where the inline type is used, so rows set this instead.
        property bool overlayStyle: false

        onOverlay: overlayStyle
        isPlaying: bar.isPlaying
        isPaused: bar.isPaused
        isMuted: bar.isMuted
        volume: bar.volume
        showVolume: false
        previousEnabled: bar.previousEnabled
        nextEnabled: bar.nextEnabled
        onTogglePlaybackRequested: bar.togglePlaybackRequested()
        onPreviousRequested: bar.previousRequested()
        onNextRequested: bar.nextRequested()
        onToggleMuteRequested: bar.toggleMuteRequested()
        onVolumeChangeRequested: function (value) {
            bar.volumeChangeRequested(value)
        }
    }

    component BarVolume: VideoVolumeControl {
        property bool overlayStyle: false

        onOverlay: overlayStyle
        visible: bar.density === "full"
        isMuted: bar.isMuted
        volume: bar.volume
        onToggleMuteRequested: bar.toggleMuteRequested()
        onVolumeChangeRequested: function (value) {
            bar.volumeChangeRequested(value)
        }
    }

    component BarUtility: VideoUtilityControls {
        density: bar.density
        studyOpen: bar.studyOpen
        canMine: bar.canMine
        isFullScreen: bar.isFullScreen
        inspectorOpen: bar.inspectorOpen
        gapFastForwardEnabled: bar.gapFastForwardEnabled
        canSaveScreenshot: bar.canSaveScreenshot
        secondarySubtitleSelected: bar.secondarySubtitleSelected
        secondarySubtitleVisible: bar.secondarySubtitleVisible
        onToggleSecondarySubtitlesRequested: bar.toggleSecondarySubtitlesRequested()
        onToggleStudyRequested: bar.toggleStudyRequested()
        onOpenVideoRequested: bar.openVideoRequested()
        onMineSubtitleRequested: bar.mineSubtitleRequested()
        onToggleInspectorRequested: bar.toggleInspectorRequested()
        onToggleFullScreenRequested: bar.toggleFullScreenRequested()
        onToggleGapFastForwardRequested: bar.toggleGapFastForwardRequested()
        onSaveScreenshotRequested: bar.saveScreenshotRequested()
    }

    component SpeedPill: Button {
        id: speedPill

        objectName: "speedButton"
        Layout.alignment: Qt.AlignVCenter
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
            color: bar.compactLayout ? Theme.overlayForeground : Theme.textPrimary
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }

        background: ContinuousRectangle {
            radius: Theme.capsuleRadius(height)
            color: bar.speedPanelOpen
                ? Theme.cardStroke
                : (bar.compactLayout ? Theme.chromeScrimControl : Theme.floatingBackground)
            border.width: Theme.cardBorderWidth
            border.color: Theme.cardStroke
        }
    }

    // Rises a few px toward the speed pill and sinks back on close. While it
    // fades out it takes no input and reports no hover, as when it vanished
    // at once.
    VideoSpeedPanel {
        id: speedPanel

        opacity: Math.min(1, speedPanelReveal.progress)
        visible: bar.speedPanelOpen || speedPanelReveal.progress > 0
        transform: RevealTranslate {
            id: speedPanelReveal

            shown: bar.speedPanelOpen
            distance: Theme.playerPopoverRise
            enterPreset: Spring.Snappy
            exitPreset: Spring.Snappy
        }
        anchors.right: parent.right
        anchors.rightMargin: bar.compactLayout ? Theme.chromeCompactInset : Theme.spacingSm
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
