// SPDX-License-Identifier: GPL-3.0-or-later
//
// A blank area that moves its ChromeWindow as a title bar does: a drag that
// begins in the window's title strip (ChromeWindow.titleBarHeight) moves the
// window through the window manager, and a double click there toggles
// maximised. Every other press, and one in the strip that stays in place, is
// an ordinary click of the area.
//
// It is the base of whatever takes blank presses over a page (InputShield,
// TitleBarArea), so a surface that covers the strip never holds the window in
// place. It finds its window itself; with the system's title bar, in full
// screen and in a window that is no ChromeWindow it is a plain MouseArea.

import QtQuick
import Niratan

MouseArea {
    id: area

    readonly property ChromeWindow chrome: Window.window as ChromeWindow
    // The whole area is title bar, wherever it lies.
    property bool wholeArea: false
    // Whether a double click toggles maximised; not where the first click takes
    // the area away.
    property bool maximizes: true
    // Whether the press now held may move the window, and where it began, in
    // scene coordinates.
    property bool carries: false
    property point pressScene

    onPressed: mouse => {
        area.pressScene = area.mapToItem(null, mouse.x, mouse.y)
        area.carries = mouse.button === Qt.LeftButton
            && area.chrome !== null && area.chrome.titleBarShown
            && (area.wholeArea || area.pressScene.y < area.chrome.titleBarHeight)
    }
    onPositionChanged: mouse => {
        if (!area.pressed || !area.carries)
            return
        const scene = area.mapToItem(null, mouse.x, mouse.y)
        const threshold = Application.styleHints.startDragDistance
        if (Math.abs(scene.x - area.pressScene.x) <= threshold
                && Math.abs(scene.y - area.pressScene.y) <= threshold)
            return
        area.carries = false
        area.chrome.startMove()
    }
    onDoubleClicked: {
        if (area.carries && area.maximizes)
            area.chrome.toggleMaximized()
    }
}
