// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import Niratan

T.Popup {
    id: control

    // A surface of its own, also when a glass panel opens it.
    Ground.glass: false

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)

    padding: Theme.popupPadding

    background: FloatingBackground {
        radius: Theme.popupRadius
    }

    enter: PopupEnter {}

    exit: Transition {
        NumberAnimation {
            property: "opacity"
            from: 1
            to: 0
            duration: Theme.motionPress
            easing.type: Theme.easingExit
        }
    }

    T.Overlay.modal: ModalDim {}
}
