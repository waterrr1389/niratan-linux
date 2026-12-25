// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import Niratan

// `Accessible.name` also names it in its tooltip.
Button {
    id: step

    // An SF Symbol name.
    property string glyph
    property int diameter: Theme.glyphButtonDiameter
    property real glyphSize: Theme.glyphSize
    property bool filled: true
    property color glyphColor: Theme.textPrimary

    implicitWidth: diameter
    implicitHeight: diameter
    padding: 0
    opacity: enabled ? 1 : Theme.disabledOpacity
    ToolTip.visible: step.hovered && step.Accessible.name !== ""
    ToolTip.text: step.Accessible.name
    ToolTip.delay: Theme.tooltipDelay
    scale: press.scale

    PressMotion {
        id: press

        pressed: step.down
    }

    // The tint replaces the chip fill rather than covering it.
    background: Item {
        StateTint {
            button: step
            radius: width / 2
            fillColor: step.filled ? Theme.fills(Ground.glass).chip : "transparent"
        }

        ContinuousRectangle {
            anchors.fill: parent
            visible: step.visualFocus
            radius: width / 2
            color: "transparent"
            border.width: Theme.focusRingWidth
            border.color: Theme.fills(Ground.glass).focusRing
        }
    }

    contentItem: Item {
        Icon {
            anchors.centerIn: parent
            name: step.glyph
            size: step.glyphSize
            color: step.glyphColor
        }
    }
}
