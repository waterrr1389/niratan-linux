// SPDX-License-Identifier: GPL-3.0-or-later
//
// The dim behind a modal popup, shared by the style's Popup, Dialog and Menu
// as their Overlay.modal. Qt writes its opacity when the popup opens and
// closes; the dim fades in with a dialog (motionNormal) and out a little
// quicker (motionFast). `instant` switches it at once, for a popup whose
// work blocks the event loop (LoadingOverlay), where a fade would leave the
// window undimmed until the work ends.
import QtQuick
import Niratan

Rectangle {
    id: dim

    property bool instant: false

    color: Theme.shadow

    Behavior on opacity {
        id: fade

        enabled: !dim.instant

        NumberAnimation {
            duration: fade.targetValue > 0 ? Theme.motionNormal : Theme.motionFast
        }
    }
}
