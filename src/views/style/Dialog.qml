// SPDX-License-Identifier: GPL-3.0-or-later
//
// Dialog in the Niratan control style, after macOS alerts and sheets: a
// rounded floating surface with a bold title, the content, and buttons along
// the bottom trailing edge. The page behind is dimmed while modal.
import QtQuick
import QtQuick.Templates as T
import Niratan

T.Dialog {
    id: control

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

    // A dialog pops in: it grows from dialogEnterScale just past full size
    // and settles while it fades in over motionNormal, then leaves with a
    // quicker fade over motionFast. A modal dialog cannot be turned around
    // by the pointer mid-entrance, so plain transitions do. The dim fades
    // with it (ModalDim.qml).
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
