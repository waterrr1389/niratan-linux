// SPDX-License-Identifier: GPL-3.0-or-later
//
// `prominent` marks a dialog's default button: DialogButtonBox resets
// `highlighted` on the buttons it creates, so the style keeps its own flag.
import QtQuick
import QtQuick.Controls.impl
import QtQuick.Templates as T
import Niratan

T.Button {
    id: control

    // A click does not take the keyboard, so the view that held it (the player
    // and its shortcuts) keeps it; Tab still reaches the control. Every
    // clickable control of this style does the same.
    focusPolicy: Qt.TabFocus

    property bool prominent: false
    readonly property bool filled: control.highlighted || control.checked || control.prominent

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)

    padding: Theme.pushButtonPadding
    // The capsule inset. A control that sets its own padding resets this too,
    // since horizontalPadding takes precedence over padding.
    horizontalPadding: Theme.pushButtonPaddingHorizontal
    spacing: Theme.pushButtonSpacing
    opacity: enabled ? 1 : Theme.disabledOpacity

    icon.width: 14
    icon.height: 14
    icon.color: filled ? Theme.textOnAccent : Theme.textPrimary

    contentItem: IconLabel {
        spacing: control.spacing
        mirrored: control.mirrored
        display: control.display
        icon: control.icon
        text: control.text
        font: control.font
        color: control.filled ? Theme.textOnAccent : Theme.textPrimary
    }

    background: ContinuousRectangle {
        implicitWidth: Theme.pushButtonMinimumWidth
        implicitHeight: Theme.controlHeight
        radius: height / 2
        // A flat button's capsule stays while its tint fades out; it has no
        // fill or stroke of its own then.
        visible: !control.flat || control.filled || control.hovered || control.down || tint.showing
                 || control.visualFocus
        color: control.filled ? Theme.accent
                              : control.flat ? "transparent" : Theme.fills(Ground.glass).control
        border.width: control.visualFocus ? Theme.focusRingWidth
                                          : control.flat || control.filled ? 0 : Theme.hairlineWidth
        border.color: control.visualFocus ? Theme.fills(Ground.glass).focusRing : Theme.fills(Ground.glass).controlStroke

        StateTint {
            id: tint

            button: control
        }
    }
}
