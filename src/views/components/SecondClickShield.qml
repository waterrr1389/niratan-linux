// SPDX-License-Identifier: GPL-3.0-or-later
//
// Keeps the second click of a double click on a surface's Close from what lay
// beneath the surface. A closing surface takes no input, so when `open` turns
// false a small spot under the pointer takes clicks for the double-click
// interval; the wheel passes. A drag in the window's title strip still moves
// the window.
//
// Declare it in the surface's page, above the surface; it fills its parent.
// ChromeWindow has one for every dialog.
import QtQuick
import Niratan

Item {
    id: guard

    property bool open: false

    anchors.fill: parent

    onOpenChanged: {
        if (guard.open) {
            hold.stop()
            return
        }
        spot.x = pointer.point.position.x - spot.width / 2
        spot.y = pointer.point.position.y - spot.height / 2
        hold.restart()
    }

    HoverHandler {
        id: pointer

        parent: guard.parent
    }

    WindowDragArea {
        id: spot

        width: 16
        height: 16
        maximizes: false
        enabled: hold.running
    }

    Timer {
        id: hold

        interval: Application.styleHints.mouseDoubleClickInterval
    }
}
