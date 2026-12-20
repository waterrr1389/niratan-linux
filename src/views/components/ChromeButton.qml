// SPDX-License-Identifier: GPL-3.0-or-later
//
// A round glyph button of the video playback chrome, following the circular
// buttons of Features/Video/VideoControlsView.swift (`episodeControls`,
// `volumeControl`, `utilityControlGroup`): a glyph on the floating surface
// that tints on hover and press, and an accent glyph with a hairline ring
// while `active`. `bordered` keeps the ring at rest, as the play and mute
// buttons draw it. `tip` is the tooltip and the accessible name.
import QtQuick
import QtQuick.Controls
import Niratan

Button {
    id: button

    property string tip
    property string symbol
    property real symbolSize: Theme.chromeGlyphSize
    property real diameter: Theme.chromeButtonDiameter
    property bool active: false
    property bool bordered: false
    // The object name of the glyph, for tests that read it.
    property string glyphName

    implicitWidth: diameter
    implicitHeight: diameter
    padding: 0
    horizontalPadding: 0
    focusPolicy: Qt.NoFocus
    scale: press.scale

    PressMotion {
        id: press

        pressed: button.down
    }

    ToolTip.visible: button.hovered && button.tip.length > 0
    ToolTip.text: button.tip
    ToolTip.delay: Theme.tooltipDelay
    Accessible.name: button.tip

    contentItem: CrossfadeIcon {
        objectName: button.glyphName
        name: button.symbol
        size: button.symbolSize
        color: button.active ? Theme.accent : Theme.textPrimary
    }

    background: ContinuousRectangle {
        id: surface

        // The button's states, read by the tints below, whose own `button`
        // property would shadow the button's id.
        readonly property bool lit: button.active || button.hovered
        readonly property bool held: button.down

        radius: height / 2
        color: Theme.floatingBackground
        border.width: button.active || button.bordered ? Theme.cardBorderWidth : 0
        border.color: Theme.cardStroke

        // The tints are translucent, so they lie over the opaque fill instead
        // of replacing it; otherwise a hovered button shows what is behind
        // it. Active, hover and press share the first tint, and a press
        // darkens it further, as the other kit buttons answer a press.
        StateTint {
            hovered: surface.lit
            pressed: surface.held
            hoverColor: Theme.cardStroke
            pressColor: Theme.cardStroke
        }

        StateTint {
            pressed: surface.held
        }
    }
}
