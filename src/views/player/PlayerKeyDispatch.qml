// SPDX-License-Identifier: GPL-3.0-or-later
//
// The player page's key handling: PlayerKeys decides which command a key
// runs and how the event is accepted (VideoPlayerScreen+Shortcuts.swift,
// VideoShortcutActions.swift); this object runs that command on the page,
// its commands, the study model or the lookup layer.

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

QtObject {
    id: dispatch

    required property PlayerPage player
    required property PlayerCommands actions
    required property MpvItem engine
    required property VideoLookupLayer lookup
    required property PlayerStudyViewModel study

    // VideoPlayerScreen+Shortcuts.swift and VideoShortcutActions.swift:
    // PlayerKeys decides which command a key runs and whether the event is
    // accepted; every command keeps its own guard.
    function handleKey(event) {
        dispatch.applyKeyDecision(event, PlayerKeys.keyPress(event.key, event.modifiers,
                                                             event.isAutoRepeat, player.fullScreen,
                                                             player.playbackReady,
                                                             player.textFieldFocused(),
                                                             player.seekInterval))
    }

    function applyKeyDecision(event, decision) {
        const result = dispatch.runKeyCommand(decision.command, decision.argument)
        if (decision.acceptance === PlayerKeys.Always)
            event.accepted = true
        else if (decision.acceptance === PlayerKeys.Result)
            event.accepted = result
    }

    // Runs one PlayerKeys command and returns its result: the boolean a
    // command reports, true for the rest.
    function runKeyCommand(command, argument) {
        switch (command) {
        case PlayerKeys.None:
            return false
        case PlayerKeys.SetShiftPressed:
            lookup.setShiftPressed(argument !== 0)
            break
        case PlayerKeys.ExitFullScreen:
            player.exitFullScreen()
            break
        case PlayerKeys.MineCurrentSubtitle:
            study.mineCurrentSubtitle()
            player.showOSD(qsTr("Mining History"), study.lastMiningNotice)
            break
        case PlayerKeys.PlayPreviousEpisode:
            return player.playPreviousEpisode()
        case PlayerKeys.PlayNextEpisode:
            return player.playNextEpisode()
        case PlayerKeys.ToggleSubtitleGapFastForward:
            actions.toggleSubtitleGapFastForward()
            break
        case PlayerKeys.ToggleSecondarySubtitles:
            actions.toggleSecondarySubtitles()
            break
        case PlayerKeys.SeekPreviousSubtitleCue:
            return study.seekPreviousSubtitleCue()
        case PlayerKeys.SeekNextSubtitleCue:
            return study.seekNextSubtitleCue()
        case PlayerKeys.AlignPreviousSubtitleToCurrentTime:
            return study.alignPreviousSubtitleToCurrentTime()
        case PlayerKeys.AlignNextSubtitleToCurrentTime:
            return study.alignNextSubtitleToCurrentTime()
        case PlayerKeys.TogglePause:
            actions.togglePause()
            break
        case PlayerKeys.Skip:
            actions.skip(argument)
            break
        case PlayerKeys.AdjustVolume:
            actions.adjustVolume(argument)
            break
        case PlayerKeys.AdjustSpeed:
            actions.adjustSpeed(argument)
            break
        case PlayerKeys.ResetSpeed:
            actions.resetSpeed()
            break
        case PlayerKeys.ToggleMute:
            actions.toggleMute()
            break
        case PlayerKeys.ToggleSubtitles:
            actions.toggleSubtitles()
            break
        case PlayerKeys.CycleSubtitles:
            actions.cycleSubtitles()
            break
        case PlayerKeys.ToggleTranscript:
            player.toggleTranscript()
            break
        case PlayerKeys.ToggleFullScreen:
            player.toggleFullScreen()
            break
        case PlayerKeys.ToggleLooping:
            actions.toggleLooping()
            break
        case PlayerKeys.RotateClockwise:
            actions.rotateClockwise()
            break
        case PlayerKeys.AdjustSubtitleDelay:
            actions.adjustSubtitleDelay(argument)
            break
        case PlayerKeys.AdjustAudioDelay:
            actions.adjustAudioDelay(argument)
            break
        case PlayerKeys.SetSubtitleDelay:
            actions.setSubtitleDelay(argument)
            break
        case PlayerKeys.SetLoopA:
            actions.setLoopA(engine.position)
            break
        case PlayerKeys.SetLoopB:
            actions.setLoopB(engine.position)
            break
        }
        return true
    }
}
