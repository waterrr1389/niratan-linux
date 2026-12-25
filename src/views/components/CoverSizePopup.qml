// SPDX-License-Identifier: GPL-3.0-or-later
//
// The cover size popover under its parent, a library toolbar's button. `moved`
// reports the rounded width the user picked.
import QtQuick
import QtQuick.Controls
import Niratan
import NiratanStyle as Style

Popup {
    id: popup

    property alias value: slider.value

    signal moved(int value)

    x: parent ? (parent.width - width) / 2 : 0
    y: parent ? parent.height + Theme.popoverOffset : 0
    // As style/Menu.qml.
    modal: true
    Overlay.modal: Item {}
    // Kept inside the window, as a popover shifts away from the edge.
    margins: Theme.spacingSm
    padding: Theme.popoverPadding

    background: Style.FloatingBackground {
        radius: Theme.popupRadius
        overContent: true
    }

    contentItem: CoverSizeSlider {
        id: slider

        onMoved: value => popup.moved(value)
    }
}
