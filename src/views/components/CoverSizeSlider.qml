// SPDX-License-Identifier: GPL-3.0-or-later
//
// `moved` reports the rounded width the user picked.
import QtQuick
import QtQuick.Controls
import Niratan

Row {
    id: control

    property real value: Theme.videoPosterDefaultWidth
    property alias sliderObjectName: slider.objectName

    signal moved(int value)

    spacing: Theme.coverSizeSpacing

    Icon {
        anchors.verticalCenter: parent.verticalCenter
        name: "photo"
        size: Theme.coverSizeSmallGlyph
        color: Theme.textSecondary
    }

    Slider {
        id: slider

        width: Theme.coverSizeSliderWidth
        anchors.verticalCenter: parent.verticalCenter
        from: Theme.coverSizeMinimum
        to: Theme.coverSizeMaximum
        stepSize: Theme.coverSizeStep
        value: control.value
        onMoved: control.moved(Math.round(value))
    }

    Icon {
        anchors.verticalCenter: parent.verticalCenter
        name: "photo"
        size: Theme.coverSizeLargeGlyph
        color: Theme.textSecondary
    }
}
