// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import Niratan

T.Slider {
    id: control

    // A click leaves the keyboard where it was (see Button.qml).
    focusPolicy: Qt.TabFocus

    property bool small: false

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitHandleWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitHandleHeight + topPadding + bottomPadding)

    padding: Theme.sliderPadding
    opacity: enabled ? 1 : Theme.disabledOpacity

    handle: ContinuousRectangle {
        x: control.leftPadding + (control.horizontal
                                  ? control.visualPosition * (control.availableWidth - width)
                                  : (control.availableWidth - width) / 2)
        y: control.topPadding + (control.horizontal
                                 ? (control.availableHeight - height) / 2
                                 : control.visualPosition * (control.availableHeight - height))
        implicitWidth: control.horizontal
                       ? (control.small ? Theme.smallSliderKnobLength : Theme.sliderKnobLength)
                       : (control.small ? Theme.smallSliderKnobThickness : Theme.sliderKnobThickness)
        implicitHeight: control.horizontal
                        ? (control.small ? Theme.smallSliderKnobThickness : Theme.sliderKnobThickness)
                        : (control.small ? Theme.smallSliderKnobLength : Theme.sliderKnobLength)
        radius: Math.min(width, height) / 2
        color: Theme.knob
        border.width: control.visualFocus ? Theme.focusRingWidth : Theme.hairlineWidth
        border.color: control.visualFocus ? Theme.fills(Ground.glass).focusRing : Theme.controlStroke
    }

    background: Item {
        x: control.leftPadding + (control.horizontal ? 0 : (control.availableWidth - width) / 2)
        y: control.topPadding + (control.horizontal ? (control.availableHeight - height) / 2 : 0)
        readonly property real thickness: control.small ? 3 : 4

        implicitWidth: control.horizontal ? Theme.sliderLength : thickness
        implicitHeight: control.horizontal ? thickness : Theme.sliderLength
        width: control.horizontal ? control.availableWidth : implicitWidth
        height: control.horizontal ? implicitHeight : control.availableHeight

        Rectangle {
            anchors.fill: parent
            radius: parent.thickness / 2
            color: Theme.fills(Ground.glass).track
        }
        Rectangle {
            x: control.horizontal && control.mirrored ? parent.width - width : 0
            y: control.horizontal ? 0 : control.visualPosition * parent.height
            width: control.horizontal ? control.position * parent.width : parent.width
            height: control.horizontal ? parent.height : control.position * parent.height
            radius: parent.thickness / 2
            color: Theme.accent
        }
    }
}
