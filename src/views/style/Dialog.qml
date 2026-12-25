// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import Niratan

T.Dialog {
    id: control

    // A surface of its own, also when a glass panel opens it.
    Ground.glass: false

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding,
                            implicitHeaderWidth,
                            implicitFooterWidth)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding
                             + (implicitHeaderHeight > 0 ? implicitHeaderHeight + spacing : 0)
                             + (implicitFooterHeight > 0 ? implicitFooterHeight + spacing : 0))

    padding: Theme.dialogPadding
    topPadding: Theme.dialogTopPadding
    spacing: Theme.dialogSpacing

    background: FloatingBackground {
        radius: Theme.dialogRadius
    }

    // A modal dialog cannot be turned around by the pointer mid-entrance, so
    // a plain transition suffices. The dim fades with it (ModalDim.qml).
    enter: Transition {
        NumberAnimation {
            property: "opacity"
            from: 0
            to: 1
            duration: Theme.motionNormal
            easing.type: Theme.easingStandard
        }
        NumberAnimation {
            property: "scale"
            from: Theme.dialogEnterScale
            to: 1
            duration: Theme.motionNormal
            easing.type: Theme.easingPop
        }
    }

    exit: Transition {
        NumberAnimation {
            property: "opacity"
            from: 1
            to: 0
            duration: Theme.motionFast
            easing.type: Theme.easingExit
        }
    }

    // For the window's SecondClickShield.
    onOpenedChanged: {
        const window = control.parent?.Window.window as ChromeWindow
        if (window)
            window.dialogOpen = control.opened
    }

    header: Label {
        text: control.title
        visible: control.title
        elide: Label.ElideRight
        font.weight: Theme.weightBold
        leftPadding: Theme.dialogPadding
        rightPadding: Theme.dialogPadding
        topPadding: Theme.dialogPadding
        bottomPadding: Theme.dialogTitleBottomPadding
    }

    footer: DialogButtonBox {
        visible: count > 0
    }

    T.Overlay.modal: ModalDim {}

    T.Overlay.modeless: Rectangle {
        color: "transparent"
    }
}
