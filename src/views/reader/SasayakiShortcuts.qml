// SPDX-License-Identifier: GPL-3.0-or-later
//
// `[` previous cue, `p` play/pause, `]` next cue, `r` replay the popup cue and
// `j` jump to it. The page's `active` covers the reader scope (which sheets are
// open, whether Sasayaki is enabled); loaded audio is checked here. `p` clears
// the lookup's remembered pause before toggling. handleKey takes the page's
// unhandled keys and reports whether it consumed one.

pragma ComponentBehavior: Bound

import QtQuick

QtObject {
    id: shortcuts

    // ReaderLookupSurface
    required property var surface
    property bool active: false

    readonly property var player: surface.player

    function handleKey(event): bool {
        if (!active || !player.hasAudio || event.modifiers !== Qt.NoModifier)
            return false
        if (event.key === Qt.Key_BracketLeft) {
            player.previousCue()
            event.accepted = true
            return true
        }
        if (event.key === Qt.Key_P) {
            surface.togglePlayback()
            event.accepted = true
            return true
        }
        if (event.key === Qt.Key_BracketRight) {
            player.nextCue()
            event.accepted = true
            return true
        }
        if (event.key === Qt.Key_R) {
            if (!surface.hasPopupCue)
                return false
            surface.replayCue()
            event.accepted = true
            return true
        }
        if (event.key === Qt.Key_J) {
            if (!surface.hasPopupCue)
                return false
            surface.jumpToCue()
            event.accepted = true
            return true
        }
        return false
    }
}
