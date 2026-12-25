// SPDX-License-Identifier: GPL-3.0-or-later
//
// One window button of WindowButtons: a thin glyph on a capsule, the shape of
// a toolbar button's tint, transparent at rest, with the kit's hover and
// press tint (StateTint) and press scale (PressMotion). The glyph is faint at
// rest, firmer while the pointer is anywhere over the title bar row
// (`rowHovered`) and full on the button's own hover, each shade one Theme token
// (windowButtonGlyphRest, windowButtonGlyphRowHover, windowButtonGlyphHover).
// `danger` (close) tints the hover and press with the danger red and turns
// the glyph white. Every colour change fades in over
// motionHover and out over motionTintOut. A glyph change crossfades
// (CrossfadeIcon). `text` is the tooltip and the accessible name; the button
// never takes the keyboard. `edgeHovered` lights the button as a hover does,
// for the pointer over its reach to the screen edge while maximised.

import QtQuick
import QtQuick.Controls
import Niratan

Button {
    id: button

    // An icon map name.
    property string symbol
    property bool danger: false
    property bool rowHovered: false
    property bool edgeHovered: false
    // On a GlassPlate the glyph and the tints take its ink.
    property bool onGlass: false
    property color ink: Theme.textPrimary

    readonly property bool engaged: button.hovered || button.down || button.edgeHovered

    implicitWidth: Theme.windowButtonWidth
    implicitHeight: Theme.windowButtonHeight
    padding: 0
    focusPolicy: Qt.NoFocus
    scale: press.scale

    PressMotion {
        id: press

        pressed: button.down
    }

    ToolTip.visible: button.hovered
    ToolTip.text: button.text
    ToolTip.delay: Theme.tooltipDelay
    Accessible.name: button.text

    contentItem: Item {
        CrossfadeIcon {
            anchors.centerIn: parent
            name: button.symbol
            size: Theme.windowButtonGlyph
            color: button.engaged
                   ? (button.danger ? Theme.overlayForeground
                      : button.onGlass ? button.ink : Theme.windowButtonGlyphHover)
                   : button.onGlass ? Qt.alpha(button.ink, Theme.glassSecondaryOpacity)
                   : button.rowHovered ? Theme.windowButtonGlyphRowHover
                                       : Theme.windowButtonGlyphRest

            Behavior on color {
                ColorAnimation {
                    duration: button.engaged || button.rowHovered ? Theme.motionHover
                                                                  : Theme.motionTintOut
                }
            }
        }
    }

    background: ContinuousRectangle {
        id: surface

        // The button's states, read by the tint below, whose own `button`
        // property would shadow the button's id.
        readonly property bool lit: button.hovered || button.edgeHovered
        readonly property bool held: button.down
        readonly property bool danger: button.danger
        readonly property bool onGlass: button.onGlass
        readonly property color glassTint: Qt.alpha(button.ink, Theme.glassStrokeOpacity)

        radius: height / 2
        color: "transparent"

        StateTint {
            hovered: surface.lit
            pressed: surface.held
            hoverColor: surface.danger ? Theme.popupDanger
                      : surface.onGlass ? surface.glassTint : Theme.hoverTint
            pressColor: surface.danger ? Theme.popupDangerLight
                      : surface.onGlass ? surface.glassTint : Theme.pressTint
        }
    }
}
