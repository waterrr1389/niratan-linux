// SPDX-License-Identifier: GPL-3.0-or-later
//
// A round glyph-only button, following Features/Video/VideoInspectorView.swift
// `VideoInspectorIconButtonStyle`: a circle of `diameter` with the faint chip
// fill when `filled`, bare otherwise, and the SF Symbol centred in `glyphColor`
// (stepper steps, Rotate and the per-slider reset; destructive glyphs pass the
// danger colour).

import QtQuick
import QtQuick.Controls
import Niratan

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
            fillColor: step.filled ? Theme.inspectorChipBackground : "transparent"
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
