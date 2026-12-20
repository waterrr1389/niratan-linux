// SPDX-License-Identifier: GPL-3.0-or-later
//
// Leaving full screen restores a maximized window: setting the visibility back
// to Windowed would drop that state.

import QtQuick

QtObject {
    id: fullScreenState

    // The attached Window.window, a QQuickWindow rather than the QML Window type.
    property var window
    readonly property bool active: fullScreenState.window
        ? fullScreenState.window.visibility === Window.FullScreen
        : false
    property bool fullScreenFromMaximized: false

    function toggle() {
        if (!fullScreenState.window)
            return
        if (fullScreenState.active) {
            fullScreenState.exit()
            return
        }
        fullScreenState.fullScreenFromMaximized =
            fullScreenState.window.visibility === Window.Maximized
        fullScreenState.window.visibility = Window.FullScreen
    }

    function exit() {
        if (fullScreenState.active)
            fullScreenState.window.visibility = fullScreenState.fullScreenFromMaximized
                ? Window.Maximized : Window.Windowed
    }
}
