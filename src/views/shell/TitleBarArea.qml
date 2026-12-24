// SPDX-License-Identifier: GPL-3.0-or-later
//
// The title bar of a frameless ChromeWindow: a drag on it moves the window
// and a double click toggles maximised (WindowDragArea). A single click does
// nothing and takes no keyboard focus.
//
// The page places it beneath every control and overlay of its title-bar
// area, so it only receives presses nothing above it takes; an InputShield
// above it moves the window in its place. It is disabled, letting every press
// through, while the window keeps the system title bar, is full screen, or is
// not a ChromeWindow (a page shown in a plain window).

import QtQuick
import Niratan

WindowDragArea {
    id: titleBar

    objectName: "windowTitleBar"
    wholeArea: true
    enabled: titleBar.chrome !== null && titleBar.chrome.titleBarShown
}
