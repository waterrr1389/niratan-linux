// SPDX-License-Identifier: GPL-3.0-or-later
//
// Gives the player page its keyboard back when the video lookup popup hides
// (a Linux focus rule; macOS returns first responder on its own). A click in the popup gives its web view the keyboard; once it hides,
// the player's shortcuts (Space, T) must work again. Hiding may already have
// dropped the focus, so the last item that held it decides; focus elsewhere is
// left alone. The page keeps its chrome rules through popupShown and
// popupHidden, which follow the focus handling.

import QtQuick
import Niratan

Item {
    id: keeper

    required property Item focusTarget
    required property VideoLookupLayer popupLayer
    // Whether the last item that held the keyboard was in the lookup popup.
    property bool lastFocusInLookup: false

    signal popupShown()
    signal popupHidden()

    function inLookup(item) {
        for (let current = item; current; current = current.parent) {
            if (current === keeper.popupLayer)
                return true
        }
        return false
    }

    Connections {
        target: keeper.Window.window

        function onActiveFocusItemChanged() {
            const focused = keeper.Window.activeFocusItem
            if (focused && focused !== keeper.Window.contentItem)
                keeper.lastFocusInLookup = keeper.inLookup(focused)
        }
    }

    Connections {
        target: keeper.popupLayer

        function onHasPopupChanged() {
            if (keeper.popupLayer.hasPopup) {
                keeper.popupShown()
                return
            }
            const focused = keeper.Window.activeFocusItem
            const dropped = focused === null || focused === keeper.Window.contentItem
            if (keeper.inLookup(focused) || (dropped && keeper.lastFocusInLookup))
                keeper.focusTarget.forceActiveFocus()
            keeper.popupHidden()
        }
    }
}
