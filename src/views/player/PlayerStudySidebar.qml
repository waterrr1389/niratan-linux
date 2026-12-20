// SPDX-License-Identifier: GPL-3.0-or-later
//
// The player page's study sidebar wiring: StudySidebar with mpv's tracks,
// transcript and A-B loop bound in, and its requests routed to mpv, the
// page and its commands. The page places it (anchors, z), opens it and
// names it studySidebar.

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

StudySidebar {
    id: studySidebar

    required property PlayerPage player
    required property MpvItem engine
    required property PlayerCommands actions

    preferredWidth: engine.videoSettings.studySidebarWidth
    layoutWidth: player.studySidebarLayoutWidth
    onWidthSaveRequested: width => engine.changeVideoSetting("studySidebarWidth", width)
    playbackReady: engine.loaded
    subtitleTracks: engine.tracks.filter(track => track.type === "sub")
    extractingTranscript: engine.extractingTranscript
    loopStart: engine.loopStart
    loopEnd: engine.loopEnd
    onLoopStartRequested: function(time) { actions.setLoopA(time) }
    onLoopEndRequested: function(time) { actions.setLoopB(time) }
    onHistoryJumpRequested: function(id) { player.jumpToHistory(id) }
    onSubtitleFileRequested: function(file) { player.loadSubtitle(file) }
    onSubtitleTrackRequested: function(trackId, extract) {
        if (trackId > 0) {
            engine.selectSubtitleTrack(trackId)
            if (extract)
                engine.extractTranscript()
        } else {
            engine.disableSubtitles()
        }
    }
    onTranscriptRequested: engine.extractTranscript()
    onCloseRequested: {
        player.studyOpen = false
        player.forceActiveFocus()
    }
}
