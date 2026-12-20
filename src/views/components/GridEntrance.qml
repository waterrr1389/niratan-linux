// SPDX-License-Identifier: GPL-3.0-or-later
//
// One card's part of a grid's content motion, which GridEntranceCue drives
// (a delegate may hold several cards, as a row of posters does):
// - the staggered entrance: a 0..1 progress on a Gentle spring that the
//   delegate binds its opacity to; play(order) replays it, held back by
//   `order` stagger steps up to the stagger limit;
// - the reorder glide: glide(dx, dy) puts the delegate back where it was
//   drawn before the reorder and springs it to its new cell (Smooth).
// The card draws `offsetX` and `offsetY` with a Translate, so nothing that
// hit-tests its geometry sees it move. A new card is at rest.
import QtQuick
import Niratan

Item {
    id: entrance

    // The item this delegate shows, as the cue's `keys` name it.
    property string key
    // How far below its place the delegate starts its entrance.
    property real rise: 0
    // Owned by their springs, which start them at rest.
    property real progress
    property real glideX
    property real glideY

    readonly property real offsetX: entrance.glideX
    readonly property real offsetY: entrance.rise * (1 - entrance.progress) + entrance.glideY
    readonly property bool gliding: glideXSpring.running || glideYSpring.running
    // True from play() until the entrance has settled, its delay included.
    readonly property bool entering: spring.running

    function play(order: int) {
        spring.delay = Math.min(order * Theme.motionStagger, Theme.motionStaggerLimit)
        spring.reset(0)
    }

    function glide(dx: real, dy: real) {
        glideXSpring.reset(dx)
        glideYSpring.reset(dy)
    }

    Spring on progress {
        id: spring

        to: 1
        preset: Spring.Gentle
    }

    Spring on glideX {
        id: glideXSpring

        to: 0
        preset: Spring.Smooth
    }

    Spring on glideY {
        id: glideYSpring

        to: 0
        preset: Spring.Smooth
    }
}
