// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Overlay.modal dim behind a popup. Qt writes its opacity when the popup
// opens and closes. `instant` switches it at once, for a popup whose work
// blocks the event loop (LoadingOverlay), where a fade would leave the window
// undimmed until the work ends. It has the window's corners, as the overlay lies
// above the frame that rounds the content.
import QtQuick
import Niratan

ContinuousRectangle {
    id: dim

    property bool instant: false

    radius: (dim.Window.window as ChromeWindow)?.frameRadius ?? 0
    color: Theme.shadow

    Behavior on opacity {
        id: fade

        enabled: !dim.instant

        NumberAnimation {
            duration: fade.targetValue > 0 ? Theme.motionNormal : Theme.motionFast
        }
    }
}
