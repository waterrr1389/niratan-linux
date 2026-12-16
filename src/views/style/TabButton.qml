// SPDX-License-Identifier: GPL-3.0-or-later
//
// Segment in the Niratan control style: a raised capsule behind the checked
// segment, plain text and glyph otherwise.
import QtQuick
import QtQuick.Controls.impl
import QtQuick.Templates as T
import Niratan

T.TabButton {
    id: control

    // A click leaves the keyboard where it was, as on macOS (see Button.qml).
    focusPolicy: Qt.TabFocus

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)

    padding: Theme.tabButtonPadding
    leftPadding: Theme.tabButtonPaddingHorizontal
    rightPadding: Theme.tabButtonPaddingHorizontal
    spacing: Theme.tabButtonSpacing
    opacity: enabled ? 1 : Theme.disabledOpacity

    icon.width: 14
    icon.height: 14
    icon.color: Theme.textPrimary

    // The bar sizes every segment to the widest; a label that changes after
    // load asks it to measure again.
    onImplicitWidthChanged: (T.TabBar.tabBar as TabBar)?.remeasure()

    contentItem: IconLabel {
        spacing: control.spacing
        mirrored: control.mirrored
        display: control.display
        icon: control.icon
        text: control.text
        font: control.font
        color: control.checked ? Theme.textPrimary : Theme.textSecondary
    }

    background: Rectangle {
        implicitHeight: Theme.controlHeight - 2 * Theme.tabBarPadding
        radius: height / 2
        color: control.checked ? Theme.segmentSelected
                               : control.hovered ? Theme.hoverTint : "transparent"
        border.width: control.visualFocus ? Theme.focusRingWidth
                                          : control.checked ? Theme.hairlineWidth : 0
        border.color: control.visualFocus ? Theme.accent : Theme.controlStroke
    }
}
