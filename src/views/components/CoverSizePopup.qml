// SPDX-License-Identifier: GPL-3.0-or-later
//
// The cover size popover of a library toolbar. `moved` reports the rounded
// width the user picked.
import QtQuick
import QtQuick.Controls
import Niratan

Popup {
    id: popup

    property alias value: slider.value

    signal moved(int value)

    // Kept inside the window, as a popover shifts away from the edge.
    margins: Theme.spacingSm
    padding: Theme.popoverPadding

    contentItem: CoverSizeSlider {
        id: slider

        onMoved: value => popup.moved(value)
    }
}
