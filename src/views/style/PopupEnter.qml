// SPDX-License-Identifier: GPL-3.0-or-later
//
// The entrance of a small floating surface: a quick fade while it grows from
// popupEnterScale, over motionFast. The style's Popup uses it as is; a menu
// (MenuMotion.qml) also sets its transform origin at its anchor.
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
