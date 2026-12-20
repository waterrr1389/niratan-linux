// SPDX-License-Identifier: GPL-3.0-or-later
//
// The press scale of a kit button: while `pressed` the button shrinks to
// `pressedScale` on a Snappy spring, and on release it springs back on a
// Bouncy one, slightly past full size before it settles. The owner binds its
// `scale` to `scale`; scaling is about the centre and moves no layout.
import QtQuick
import Niratan

QtObject {
    id: motion

    property bool pressed: false
    property real pressedScale: Theme.iconPressedScale

    // 0 at rest, 1 fully pressed; owned by the spring.
    property real progress

    Spring on progress {
        to: motion.pressed ? 1 : 0
        preset: motion.pressed ? Spring.Snappy : Spring.Bouncy
    }

    readonly property real scale: 1 - (1 - motion.pressedScale) * motion.progress
}
