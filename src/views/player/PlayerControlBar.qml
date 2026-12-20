// SPDX-License-Identifier: GPL-3.0-or-later
//
// The player page's control bar wiring: VideoControlBar (VideoControlsView.swift)
// with the page's playback snapshot bound in and its intents routed to the
// page, its commands, the study and Inspector models and the open menu. The
// page places it (anchors, y, z) and names it videoControlBar.

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

VideoControlBar {
    id: controlBar

    required property PlayerPage player
    required property MpvItem engine
    required property PlayerCommands actions
    required property PlayerStudyViewModel study
    required property PlayerInspectorViewModel inspector
    required property StudySidebar sidebar
    required property VideoOpenMenu menu

    chapters: engine.chapters
    layoutMode: player.compactChrome ? "compactBottom" : "floating"
    videoFileSet: player.videoFile.toString().length > 0
    chromeShown: player.chromeShown
    isPlaying: engine.loaded && !engine.paused
    isPaused: engine.paused
    isMuted: engine.muted
    volume: engine.volume
    currentTime: player.displayTime
    duration: engine.duration
    speed: engine.speed
    scrubbing: player.scrubbing
    scrubTime: player.scrubTime
    canMine: study.canMine
    studyOpen: player.studyOpen
    isFullScreen: player.fullScreen
    speedPanelOpen: player.speedPanelOpen
    inspectorOpen: player.inspectorOpen
    previousEnabled: inspector.canPlayPreviousEpisode
    nextEnabled: inspector.canPlayNextEpisode
    gapFastForwardEnabled: engine.videoSettings.videoSubtitleGapFastForwardEnabled
    canSaveScreenshot: player.canSaveScreenshot
    secondarySubtitleSelected: engine.secondarySubtitleId > 0
    secondarySubtitleVisible: engine.videoSettings.videoSecondarySubtitleVisible !== false
    onToggleSecondarySubtitlesRequested: actions.toggleSecondarySubtitles()

    onTogglePlaybackRequested: actions.togglePause()
    onPreviousRequested: player.playPreviousEpisode()
    onNextRequested: player.playNextEpisode()
    onVolumeChangeRequested: function (value) {
        actions.setVolume(value)
    }
    onToggleMuteRequested: actions.toggleMute()
    onSpeedChangeRequested: function (value) {
        actions.setSpeed(value)
    }
    onSpeedPanelToggleRequested: {
        player.speedPanelOpen = !player.speedPanelOpen
        player.notePointerMovement()
    }
    onSpeedPanelCloseRequested: player.speedPanelOpen = false
    onToggleStudyRequested: {
        if (player.studyOpen && sidebar.selectedTab === 0) {
            player.studyOpen = false
        } else {
            sidebar.selectedTab = 0
            player.studyOpen = true
        }
        player.forceActiveFocus()
    }
    onOpenVideoRequested: menu.popup()
    onMineSubtitleRequested: study.mineCurrentSubtitle()
    onToggleInspectorRequested: player.toggleInspector()
    onToggleFullScreenRequested: player.toggleFullScreen()
    onToggleGapFastForwardRequested: actions.toggleSubtitleGapFastForward()
    onSaveScreenshotRequested: player.requestScreenshot()
    onScrubStarted: function (seconds) {
        player.scrubbing = true
        player.scrubTime = seconds
        player.chromeVisible = true
    }
    onScrubUpdated: function (seconds) {
        player.scrubTime = seconds
    }
    onScrubFinished: function (seconds) {
        player.scrubbing = false
        engine.seek(seconds)
        player.notePointerMovement()
    }
    onBarHoverChanged: function (hovered) {
        player.barHovered = hovered
        if (hovered)
            player.notePointerMovement()
        else
            player.scheduleHide()
    }
    onSpeedPanelHoverChanged: function (hovered) {
        player.speedPanelHovered = hovered
        if (!hovered)
            player.scheduleHide()
    }
}
