// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Niratan

Item {
    id: control

    property string symbol
    property bool active: true

    signal activated()

    width: Theme.lookupControlWidth
    height: Theme.lookupControlHeight
    opacity: control.active ? 1.0 : 0.3

    Icon {
        anchors.centerIn: parent
        name: control.symbol
        size: Theme.lookupControlGlyph
        color: Theme.textSecondary
    }

    // An inactive control still takes the click, so it never falls through to
    // the page or the video below the card. An item rather than a TapHandler:
    // a handler's passive grab lets the press reach the video stage's own tap
    // handler too, which toggled playback.
    MouseArea {
        anchors.fill: parent
        onClicked: {
            if (control.active)
                control.activated()
        }
    }
}
