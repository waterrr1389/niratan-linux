// SPDX-License-Identifier: GPL-3.0-or-later
//
// One of several contents of the same sheet, fading as they replace each other.
import QtQuick
import Niratan

PanelScaffold {
    property bool shown: false

    anchors.fill: parent
    enabled: shown
    opacity: shown ? 1 : 0
    visible: opacity > 0

    Behavior on opacity {
        NumberAnimation {
            duration: Theme.motionNormal
            easing.type: Theme.easingStandard
        }
    }
}
