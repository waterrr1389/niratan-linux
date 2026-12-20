// SPDX-License-Identifier: GPL-3.0-or-later
//
// Radio button in the Niratan control style, after the macOS radio button: a
// small circle, filled with the accent and a white dot when checked.
import QtQuick
import QtQuick.Templates as T
import Niratan

T.RadioButton {
    id: control

    // A click leaves the keyboard where it was, as on macOS (see Button.qml).
    focusPolicy: Qt.TabFocus

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding,
                             implicitIndicatorHeight + topPadding + bottomPadding)

    padding: Theme.radioButtonPadding
    spacing: Theme.radioButtonSpacing
    opacity: enabled ? 1 : Theme.disabledOpacity

    indicator: Rectangle {
        implicitWidth: Theme.radioButtonIndicatorSize
        implicitHeight: Theme.radioButtonIndicatorSize
        x: control.text ? (control.mirrored ? control.width - width - control.rightPadding
                                            : control.leftPadding)
                        : control.leftPadding + (control.availableWidth - width) / 2
        y: control.topPadding + (control.availableHeight - height) / 2
        radius: width / 2
        color: control.checked ? Theme.accent : Theme.fieldBackground
        border.width: control.visualFocus ? Theme.focusRingWidth
                                           : control.checked ? 0 : Theme.hairlineWidth
        border.color: control.visualFocus ? Theme.accent : Theme.controlStroke

        Rectangle {
            anchors.centerIn: parent
            width: Theme.radioButtonDotSize
            height: Theme.radioButtonDotSize
            radius: Theme.radioButtonDotRadius
            color: Theme.textOnAccent
            visible: control.checked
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
