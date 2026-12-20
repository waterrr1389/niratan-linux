// SPDX-License-Identifier: GPL-3.0-or-later
//
// The physical feedback of a card in a grid (a book, a video poster): it lifts,
// grows and casts a deeper shadow while hovered or dragged, and sinks while
// pressed. Each input has its own 0..1 progress on a Spring, so reversing any
// of them halfway turns around from where it is: hover on Snappy, press on
// Snappy going down and Bouncy coming back, drag on Bouncy.
//
// The card reads `offset` (its y within its cell, negative is up),
// `cardScale` (its scale) and `shadow` (the share of its deep shadow to show). Hover and
// drag combine by the larger of each, not their sum, so a hovered card that is
// dragged lifts exactly to the drag values; the press sink multiplies on top.
// The card-specific distances and scales are passed in.
import QtQuick
import Niratan

Item {
    id: lift

    property bool hovered: false
    property bool pressed: false
    property bool dragged: false

    property real hoverLift: 0
    property real hoverScale: 1
    property real hoverShadow: 0
    property real pressScale: 1
    property real dragLift: 0
    property real dragScale: 1

    // Owned by their springs, which start them at rest at their targets.
    property real hover
    property real press
    property real drag

    Spring on hover {
        to: lift.hovered ? 1 : 0
        preset: Spring.Snappy
    }

    Spring on press {
        to: lift.pressed ? 1 : 0
        preset: lift.pressed ? Spring.Snappy : Spring.Bouncy
    }

    Spring on drag {
        to: lift.dragged ? 1 : 0
        preset: Spring.Bouncy
    }

    readonly property real offset: -Math.max(lift.hover * lift.hoverLift, lift.drag * lift.dragLift)
    readonly property real cardScale: (1 + Math.max(lift.hover * (lift.hoverScale - 1),
                                                    lift.drag * (lift.dragScale - 1)))
                                      * (1 - lift.press * (1 - lift.pressScale))
    readonly property real shadow: Math.max(0, Math.min(1, Math.max(lift.hover * lift.hoverShadow,
                                                                    lift.drag)))
}
