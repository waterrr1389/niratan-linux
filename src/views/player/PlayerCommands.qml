// SPDX-License-Identifier: GPL-3.0-or-later
//
// The player page's playback, track, delay, A-B loop and subtitle commands,
// following VideoShortcutActions.swift, VideoPlayerScreen+OSD.swift and
// VideoPlayerViewModel.swift as listed in PlayerPage.qml. Each command keeps
// its own guard and OSD text; the page, its key dispatch, control bar,
// study sidebar and Inspector call them here.

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

QtObject {
    id: commands

    required property PlayerPage player
    required property MpvItem engine
    required property StudySidebar sidebar

    function togglePause() {
        if (!engine.loaded)
            return
        engine.togglePause()
        player.notePointerMovement()
    }

    function skip(delta) {
        if (!engine.loaded || engine.duration <= 0)
            return
        engine.skip(delta)
    }

    function setVolume(value) {
        if (!engine.loaded)
            return
        const level = PlayerKeys.volumeLevel(value)
        engine.volume = level.volume
        player.showOSD(qsTr("Volume"), level.text, level.meter)
    }

    function adjustVolume(delta) {
        commands.setVolume(engine.volume + delta)
    }

    function toggleMute() {
        if (!engine.loaded)
            return
        engine.muted = !engine.muted
        player.showOSD(qsTr("Volume"), engine.muted ? qsTr("Muted") : qsTr("Unmuted"),
                     engine.muted ? 0 : engine.volume / 100)
    }

    function setSpeed(value) {
        if (!engine.loaded)
            return
        engine.speed = value
        // Swift shows the normalized request; while a subtitle gap accelerates,
        // the engine keeps the temporary speed and only the base moves.
        player.showOSD(qsTr("Speed"), player.formatSpeed(value))
    }

    function adjustSpeed(delta) {
        commands.setSpeed(engine.speed + delta)
    }

    function resetSpeed() {
        if (!engine.loaded)
            return
        engine.resetSpeed()
        player.showOSD(qsTr("Speed"), player.formatSpeed(1.0))
    }

    function setSubtitleDelay(value) {
        if (!player.playbackReady)
            return
        const delay = PlayerKeys.clampSubtitleDelay(value)
        engine.subtitleDelay = delay
        player.showOSD(qsTr("Subtitle Delay"), player.formatDelay(delay))
    }

    function adjustSubtitleDelay(delta) {
        commands.setSubtitleDelay(engine.subtitleDelay + delta)
    }

    function setAudioDelay(value) {
        if (!engine.loaded)
            return
        const delay = PlayerKeys.clampAudioDelay(value)
        engine.audioDelay = delay
        player.showOSD(qsTr("Audio Delay"), player.formatDelay(delay))
    }

    function adjustAudioDelay(delta) {
        commands.setAudioDelay(engine.audioDelay + delta)
    }

    // VideoPlayerScreen.setSubtitleDelayWithOSD: the Inspector changes the
    // delay before a file is loaded, so these actions skip the loaded guard
    // the shortcut actions keep (Decision).
    function applySubtitleDelay(value) {
        const delay = PlayerKeys.clampSubtitleDelay(value)
        engine.subtitleDelay = delay
        player.showOSD(qsTr("Subtitle Delay"), player.formatDelay(delay))
    }

    function applyAudioDelay(value) {
        const delay = PlayerKeys.clampAudioDelay(value)
        engine.audioDelay = delay
        player.showOSD(qsTr("Audio Delay"), player.formatDelay(delay))
    }

    // PlayerInspectorPanel.selectTrackRequested: sub goes through the
    // remembering subtitle calls, audio and video set vid/aid.
    function applyTrackSelection(type, id) {
        if (type === "sub") {
            if (id > 0) {
                engine.selectSubtitleTrack(id)
                engine.subtitlesVisible = true
            } else {
                engine.disableSubtitles()
            }
        } else if (type === "audio" || type === "video") {
            engine.selectTrack(type, id)
        }
    }

    function toggleSubtitles() {
        if (!engine.loaded)
            return
        engine.toggleSubtitles()
        player.showOSD(qsTr("Subtitles"),
                     engine.subtitlesVisible ? qsTr("On") : qsTr("Off"))
    }

    function cycleSubtitles() {
        if (!engine.loaded)
            return
        const id = engine.cycleSubtitles()
        if (id === 0) {
            player.showOSD(qsTr("Subtitles Off"), "")
        } else if (id > 0) {
            const track = sidebar.subtitleTracks.find(track => track.id === id)
            if (track)
                player.showOSD(qsTr("Subtitle Track"), track.title || track.language
                             || qsTr("Subtitle Track %1").arg(id))
        }
    }

    function setLoopA(time) {
        if (!engine.loaded)
            return
        if (!engine.setABLoopStartAt(time)) {
            player.showOSD(qsTr("A-B Loop"), qsTr("Cannot set A here"))
            return
        }
        player.showOSD(qsTr("A-B Loop"), qsTr("A set"))
    }

    function setLoopB(time) {
        if (!engine.loaded)
            return
        if (engine.loopStart < 0) {
            player.showOSD(qsTr("A-B Loop"), qsTr("Set A first"))
            return
        }
        if (!engine.setABLoopEndAt(time)) {
            player.showOSD(qsTr("A-B Loop"), qsTr("B must come after A"))
            return
        }
        player.showOSD(qsTr("A-B Loop"), qsTr("B set"))
    }

    function clearABLoop() {
        if (!engine.loaded)
            return
        engine.clearABLoop()
        player.showOSD(qsTr("A-B Loop"), qsTr("Cleared"))
    }

    function toggleLooping() {
        if (!engine.loaded)
            return
        engine.looping = !engine.looping
        player.showOSD(qsTr("Loop"), engine.looping ? qsTr("On") : qsTr("Off"))
    }

    function rotateClockwise() {
        if (engine.loaded)
            engine.rotateClockwise()
    }

    // VideoPlayerScreen.swift toggleSubtitleGapFastForward: flip the durable
    // preference; the engine reloads it and reevaluates the current position.
    function toggleSubtitleGapFastForward() {
        engine.changeVideoSetting("videoSubtitleGapFastForwardEnabled",
                               !engine.videoSettings.videoSubtitleGapFastForwardEnabled)
    }

    // Shift+V and the bar button flip the stored secondary subtitle visibility.
    function toggleSecondarySubtitles() {
        const visible = engine.videoSettings.videoSecondarySubtitleVisible === false
        engine.changeVideoSetting("videoSecondarySubtitleVisible", visible)
        player.showOSD(qsTr("Secondary Subtitles"), visible ? qsTr("On") : qsTr("Off"))
    }
}
