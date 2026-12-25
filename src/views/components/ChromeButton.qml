// SPDX-License-Identifier: GPL-3.0-or-later
//
// `active` draws an accent glyph with a hairline ring; `bordered` keeps the
// ring at rest. `onGlass` leaves out the fill, for a button on a surface the
// picture shows through. `tip` is the tooltip and the accessible name.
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
    property bool onGlass: false
    // On glass only the glyph tells that the button is active.
    readonly property bool chosen: button.active && button.onGlass
    // The glyph's colour, which the ring and the tints follow on glass.
    property color ink: Theme.textPrimary
    readonly property color ringColor: button.onGlass ? Qt.alpha(button.ink, Theme.glassStrokeOpacity)
                                                      : Theme.cardStroke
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
        chosen: button.chosen
        color: button.chosen ? Theme.chosenInk(button.ink)
             : button.active ? Theme.accent : button.ink
    }

    background: ContinuousRectangle {
        id: surface

        // The button's states, read by the tints below, whose own `button`
        // property would shadow the button's id.
        readonly property bool lit: button.active && !button.chosen || button.hovered
        readonly property bool held: button.down

        radius: height / 2
        color: button.onGlass ? "transparent" : Theme.floatingBackground
        border.width: !button.chosen && (button.active || button.bordered) ? Theme.cardBorderWidth : 0
        border.color: button.ringColor

        // The tints are translucent, so they lie over the opaque fill instead
        // of replacing it; otherwise a hovered button shows what is behind
        // it. Active, hover and press share the first tint, and a press
        // darkens it further, as the other kit buttons answer a press.
        StateTint {
            hovered: surface.lit
            pressed: surface.held
            hoverColor: button.ringColor
            pressColor: button.ringColor
        }

        StateTint {
            pressed: surface.held
        }
    }
}
