// SPDX-License-Identifier: GPL-3.0-or-later
//
// Generic popup in the Niratan control style: the floating surface.
import QtQuick
import QtQuick.Templates as T
import Niratan

T.Popup {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)

    padding: Theme.popupPadding

    background: FloatingBackground {
        radius: Theme.popupRadius
    }

    // A small floating surface: a quick fade and settle in, a quicker exit.
    enter: Transition {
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

    exit: Transition {
        NumberAnimation {
            property: "opacity"
            from: 1
            to: 0
            duration: Theme.motionPress
            easing.type: Theme.easingExit
        }
    }

    T.Overlay.modal: Rectangle {
        color: Theme.shadow
    }
}
