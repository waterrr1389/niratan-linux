// SPDX-License-Identifier: GPL-3.0-or-later
//
// List row in the Niratan control style, after macOS source list and table
// rows: a rounded hover tint, and the accent fill with white text while
// highlighted.
import QtQuick
import QtQuick.Controls.impl
import QtQuick.Templates as T
import Niratan

T.ItemDelegate {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding,
                             implicitIndicatorHeight + topPadding + bottomPadding)

    padding: Theme.itemDelegatePadding
    leftPadding: Theme.itemDelegatePaddingHorizontal
    rightPadding: Theme.itemDelegatePaddingHorizontal
    spacing: Theme.itemDelegateSpacing
    opacity: enabled ? 1 : Theme.disabledOpacity

    icon.width: 16
    icon.height: 16
    icon.color: control.highlighted ? Theme.textOnAccent : Theme.textPrimary

    contentItem: IconLabel {
        spacing: control.spacing
        mirrored: control.mirrored
        display: control.display
        alignment: control.display === IconLabel.IconOnly
                   || control.display === IconLabel.TextUnderIcon ? Qt.AlignCenter : Qt.AlignLeft
        icon: control.icon
        text: control.text
        font: control.font
        color: control.highlighted ? Theme.textOnAccent : Theme.textPrimary
    }

    background: ContinuousRectangle {
        implicitWidth: Theme.itemDelegateMinimumWidth
        implicitHeight: Theme.controlHeight
        radius: Theme.rowRadius
        // The highlight follows the keyboard through a list, so it switches
        // at once; only the hover and press tint fade.
        color: control.highlighted ? Theme.accent : "transparent"
        border.width: control.visualFocus ? Theme.focusRingWidth : 0
        border.color: Theme.accent

        // Beneath the focus ring and the highlight, where the fill it
        // replaces lay.
        StateTint {
            z: -1
            button: control
            active: !control.highlighted
        }
    }
}
