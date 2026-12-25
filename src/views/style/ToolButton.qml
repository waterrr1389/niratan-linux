// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.impl
import QtQuick.Templates as T
import Niratan

T.ToolButton {
    id: control

    // A click leaves the keyboard where it was (see Button.qml).
    focusPolicy: Qt.TabFocus

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)

    // On glass only the glyph or label tells that the button is on.
    readonly property bool chosen: control.checked && control.Ground.glass
    readonly property color tone: control.checked ? Theme.fills(control.Ground.glass).chosen
                                                  : Theme.textPrimary

    padding: Theme.toolButtonPadding
    spacing: Theme.toolButtonSpacing
    opacity: enabled ? 1 : Theme.disabledOpacity

    icon.width: 16
    icon.height: 16
    icon.color: control.tone

    contentItem: IconLabel {
        spacing: control.spacing
        mirrored: control.mirrored
        display: control.display
        icon: control.icon
        text: control.text
        font: control.font
        color: control.tone
    }

    background: ContinuousRectangle {
        implicitWidth: Theme.controlHeight
        implicitHeight: Theme.controlHeight
        radius: height / 2
        color: "transparent"
        border.width: control.visualFocus ? Theme.focusRingWidth : 0
        border.color: Theme.fills(Ground.glass).focusRing

        // Beneath the focus ring.
        StateTint {
            z: -1
            button: control
            hovered: control.hovered || control.checked && !control.chosen
        }
    }
}
