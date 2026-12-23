// SPDX-License-Identifier: GPL-3.0-or-later
//
// A surface's show-and-hide on one spring: a 0..1 `progress` that follows
// `shown`, and the few px the surface travels while it fades. As a transform
// it moves only the pixels, so the surface's own geometry, which other items
// may read, stays where it is.
//
//     transform: RevealTranslate { id: reveal; shown: panel.open; distance: Theme.<rise> }
//     opacity: Math.min(1, reveal.progress)
//     visible: panel.open || reveal.progress > 0
//
// `distance` is the offset at progress 0, positive below the surface's place,
// so a positive distance rises into place and sinks back out. Panels, popovers
// and the chrome around them all move on Snappy, as the main window's sidebar
// does; only a surface that pops in (a toast) names another `enterPreset`. A
// change of `shown` mid-motion turns around from where the surface is.
// `snap()` ends the motion at once, for a surface another one replaces in the
// same place.

import QtQuick
import Niratan

Translate {
    id: reveal

    property bool shown: false
    property real distance: 0
    property int enterPreset: Spring.Snappy
    property real progress: 0

    Spring on progress {
        id: spring

        to: reveal.shown ? 1 : 0
        preset: reveal.shown ? reveal.enterPreset : Spring.Snappy
    }

    y: (1 - reveal.progress) * reveal.distance

    function snap() {
        spring.snap()
    }
}
