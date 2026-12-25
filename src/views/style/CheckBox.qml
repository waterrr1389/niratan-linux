// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import Niratan

T.CheckBox {
    id: control

    // A click leaves the keyboard where it was (see Button.qml).
    focusPolicy: Qt.TabFocus

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding,
                             implicitIndicatorHeight + topPadding + bottomPadding)

    padding: Theme.checkBoxPadding
    spacing: Theme.checkBoxSpacing
    opacity: enabled ? 1 : Theme.disabledOpacity

    indicator: Rectangle {
        readonly property bool on: control.checkState !== Qt.Unchecked

        implicitWidth: Theme.checkBoxIndicatorSize
        implicitHeight: Theme.checkBoxIndicatorSize
        x: control.text ? (control.mirrored ? control.width - width - control.rightPadding
                                            : control.leftPadding)
                        : control.leftPadding + (control.availableWidth - width) / 2
        y: control.topPadding + (control.availableHeight - height) / 2
        radius: Theme.checkBoxIndicatorRadius
        color: on ? Theme.accent : Theme.fills(Ground.glass).field
        border.width: control.visualFocus ? Theme.focusRingWidth : on ? 0 : Theme.hairlineWidth
        // On the accent fill an accent ring would not show.
        border.color: !control.visualFocus ? Theme.controlStroke
                      : on ? Theme.textPrimary : Theme.fills(Ground.glass).focusRing

        Icon {
            anchors.centerIn: parent
            size: Theme.checkBoxGlyphSize
            name: "checkmark"
            color: Theme.textOnAccent
            visible: control.checkState === Qt.Checked
        }
        Rectangle {
            anchors.centerIn: parent
            width: Theme.checkBoxDashWidth
            height: Theme.checkBoxDashHeight
            radius: Theme.checkBoxDashRadius
            color: Theme.textOnAccent
            visible: control.checkState === Qt.PartiallyChecked
        }
    }

    contentItem: Text {
        leftPadding: control.indicator && !control.mirrored ? control.indicator.width + control.spacing : 0
        rightPadding: control.indicator && control.mirrored ? control.indicator.width + control.spacing : 0
        text: control.text
        font: control.font
        color: Theme.textPrimary
        elide: Text.ElideRight
        verticalAlignment: Text.AlignVCenter
    }
}
