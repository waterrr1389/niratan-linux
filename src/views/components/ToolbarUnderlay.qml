// SPDX-License-Identifier: GPL-3.0-or-later
//
// What lies between a toolbar row and the page's `view` while that scrolls
// beneath the row and the row's groups are glass: the capture they share
// (`backdrop`), the fade that keeps covers from running into the window's edge,
// and the title bar, which the view would otherwise cover. Declared first in the
// row, and nothing without a `view`. The view starts at the row's own corner.

import QtQuick
import Niratan

Item {
    id: underlay

    property Item view: null
    readonly property Item backdrop: underlay.view ? strip : null

    anchors.fill: parent
    visible: underlay.view !== null

    // The view draws no ground of its own, and glass shows a gap in it black.
    Rectangle {
        parent: underlay.view
        z: -1
        visible: underlay.visible
        width: underlay.width
        height: underlay.height
        color: Theme.windowBackground
    }

    GlassBackdrop {
        id: strip

        anchors.fill: parent
        source: underlay.view
    }

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop {
                position: 0
                color: Qt.alpha(Theme.windowBackground, Theme.toolbarFadeOpacity)
            }
            GradientStop {
                position: 1
                color: Qt.alpha(Theme.windowBackground, 0)
            }
        }
    }

    TitleBarArea {
        anchors.fill: parent
    }
}
