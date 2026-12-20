// SPDX-License-Identifier: GPL-3.0-or-later
//
// The player page's on-screen display and the auto-hide of its playback
// chrome, following VideoPlayerScreen+OSD.swift and
// VideoPlayerScreen+Chrome.swift. The OSD text and the chrome visibility
// stay page properties; this object sets them and owns their timers.

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

QtObject {
    id: chrome

    required property PlayerPage player
    required property MpvItem engine
    required property VideoLookupLayer lookup

    readonly property Timer hideTimer: Timer {
        interval: 1000
        onTriggered: chrome.handleHideTimeout()
    }

    readonly property Timer osdTimer: Timer {
        interval: 1350
        onTriggered: {
            chrome.player.osdTitle = ""
            chrome.player.osdValue = ""
        }
    }

    // The window's buttons hold the chrome as the bar does; leaving them
    // gives the same grace before it hides.
    readonly property bool windowButtonsHovered: chrome.player.windowButtonsHovered
    onWindowButtonsHoveredChanged: {
        if (!chrome.windowButtonsHovered)
            chrome.scheduleHide()
    }

    function showOSD(title, value, meter) {
        player.osdTitle = title
        player.osdValue = value
        player.osdMeter = meter === undefined ? -1 : meter
        osdTimer.restart()
    }

    // VideoPlayerScreen+Chrome.swift: reveal on pointer movement and on the
    // episode commands; hiding is scheduled only once a video is loaded.
    function notePointerMovement() {
        player.chromeVisible = true
        chrome.scheduleHide()
    }

    function scheduleHide() {
        if (!engine.loaded || player.studyOpen || player.inspectorOpen
                || player.timelinePreviewActive) {
            hideTimer.stop()
            return
        }
        hideTimer.restart()
    }

    function handleHideTimeout() {
        if (player.barHovered || player.windowButtonsHovered || player.speedPanelHovered
                || player.scrubbing || engine.paused
                || player.speedPanelOpen || player.inspectorOpen || lookup.hasPopup
                || player.timelinePreviewActive)
            return
        if (player.speedPanelOpen)
            player.speedPanelOpen = false
        player.chromeVisible = false
    }

    // VideoPlayerScreen.updateTimelinePreview / clearTimelinePreview mirror:
    // the capsule keeps the chrome visible without scheduling its hide, and
    // the auto-hide resumes once the capsule clears.
    function refreshTimelinePreviewChrome() {
        if (player.timelinePreviewActive) {
            player.chromeVisible = true
            hideTimer.stop()
        } else {
            chrome.scheduleHide()
        }
    }
}
