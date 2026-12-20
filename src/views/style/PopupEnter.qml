// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Niratan

Transition {
    NumberAnimation {
        property: "opacity"
        from: 0
        to: 1
        duration: Theme.motionFast
        easing.type: Theme.easingStandard
    }
    NumberAnimation {
        property: "scale"
        from: Theme.popupEnterScale
        to: 1
        duration: Theme.motionFast
        easing.type: Theme.easingStandard
    }
}
