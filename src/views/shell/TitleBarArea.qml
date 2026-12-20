// SPDX-License-Identifier: GPL-3.0-or-later
//
// The title bar of a frameless ChromeWindow: a drag on it moves the window
// through the window manager and a double click toggles maximised. A single
// click does nothing and takes no keyboard focus.
//
// The page places it beneath every control and overlay of its title-bar
// area, so it only receives presses nothing above it takes. It finds its
// window itself and is disabled, letting every press through,
// while the window keeps the system title bar, is full screen, or is not a
// ChromeWindow (a page shown in a plain window).

import QtQuick
import Niratan

Item {
    id: titleBar

    readonly property ChromeWindow chrome: Window.window as ChromeWindow
    // Where the press began, in scene coordinates, and whether this press
    // already handed the window to the window manager.
    property point pressScene
    property bool moving: false

    objectName: "windowTitleBar"
    enabled: titleBar.chrome !== null && titleBar.chrome.titleBarShown

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton

        onPressed: function (mouse) {
            titleBar.pressScene = mapToItem(null, mouse.x, mouse.y)
            titleBar.moving = false
        }
        onPositionChanged: function (mouse) {
            if (titleBar.moving)
                return
            const scene = mapToItem(null, mouse.x, mouse.y)
            const threshold = Application.styleHints.startDragDistance
            if (Math.abs(scene.x - titleBar.pressScene.x) <= threshold
                    && Math.abs(scene.y - titleBar.pressScene.y) <= threshold)
                return
            titleBar.moving = true
            titleBar.chrome.startMove()
        }
        onReleased: titleBar.moving = false
        onCanceled: titleBar.moving = false
        onDoubleClicked: titleBar.chrome.toggleMaximized()
    }
}
