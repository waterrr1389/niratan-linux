// SPDX-License-Identifier: GPL-3.0-or-later
//
// The press and hover tint laid over a control's background, in the
// background's shape: pressColor while pressed, else hoverColor while
// hovered. Every kit and style surface with a hover or press tint draws it
// through this item.
//
// The tint fades in over motionHover and out over the slower motionTintOut;
// hover to press and back crossfades the colour over motionPress. The layer's
// opacity fades, never its colour from transparent, which would pass through
// a grey in dark mode. A reversal halfway continues from the current opacity
// and the end state is always the one the input left.
//
// `fillColor` is a fill the tint replaces rather than covers (a chip's faint
// fill): it fades out as the tint fades in, so both ends look exactly as a
// background that switched between the two.
import QtQuick
import QtQuick.Templates as T
import Niratan

Item {
    id: tint

    // A button gives hovered and pressed; a surface without one (a
    // TapHandler row, a ComboBox) sets them itself.
    property T.AbstractButton button: null
    property bool hovered: tint.button?.hovered ?? false
    property bool pressed: tint.button?.down ?? false
    // False while the surface shows a state that takes no tint (selected,
    // highlighted, prominent).
    property bool active: true
    property color hoverColor: Theme.hoverTint
    property color pressColor: Theme.pressTint
    property color fillColor: "transparent"
    // The background's radius, whether it is a plain Rectangle or a
    // ContinuousRectangle; the tint draws continuous corners either way, so
    // over a ContinuousRectangle it follows the same outline.
    property real radius: (tint.parent as Rectangle)?.radius
                          ?? (tint.parent as ContinuousRectangle)?.radius ?? 0

    readonly property bool shown: tint.active && (tint.pressed || tint.hovered)
    // True while any of the tint is painted, the fade-out included.
    readonly property bool showing: tintLayer.visible

    anchors.fill: parent

    ContinuousRectangle {
        anchors.fill: parent
        radius: tint.radius
        color: tint.fillColor
        opacity: 1 - tintLayer.opacity
        visible: opacity > 0 && tint.fillColor.a > 0
    }

    ContinuousRectangle {
        id: tintLayer

        anchors.fill: parent
        radius: tint.radius
        opacity: tint.shown ? 1 : 0
        visible: opacity > 0

        Behavior on opacity {
            id: fade

            NumberAnimation {
                duration: fade.targetValue > 0 ? Theme.motionHover : Theme.motionTintOut
            }
        }

        // An invisible layer takes its colour at once, so a tint that
        // appears never crossfades from the one it last showed.
        Behavior on color {
            enabled: tintLayer.visible

            ColorAnimation {
                duration: Theme.motionPress
            }
        }
    }

    // The colour holds while the tint fades out, so a release outside the
    // control fades the press tint rather than crossfading it to the hover
    // tint on the way.
    Binding {
        when: tint.shown
        target: tintLayer
        property: "color"
        value: tint.pressed ? tint.pressColor : tint.hoverColor
        restoreMode: Binding.RestoreNone
    }
}
