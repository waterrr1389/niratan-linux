// SPDX-License-Identifier: GPL-3.0-or-later
//
// The pop-in of a small badge or checkmark, shared by CheckBadge and
// PickerCheckmark. When the target is shown, it grows from popEnterScale
// past full size and settles on a Bouncy spring while it fades in; the
// owner binds its scale and opacity to this piece's. Hiding is at once.
//
//     PopIn { id: pop; target: badge }
//     scale: pop.scale
//     opacity: pop.opacity
//
// Only the target's own visibility pops it. A target that becomes visible
// because an ancestor did (a page shown again, a menu opened, a row created
// by scrolling) is simply there, as is one created visible. Qt reports a
// visibility change to the children before the item that caused it, so a
// change seen while the parent's last reported visibility was hidden came
// from an ancestor.
import QtQuick
import Niratan

QtObject {
    id: pop

    required property Item target

    // 0 at the start of the entrance, 1 at rest; owned by the spring.
    property real progress

    Spring on progress {
        id: spring

        to: 1
        preset: Spring.Bouncy
    }

    readonly property real scale: Theme.popEnterScale + (1 - Theme.popEnterScale) * pop.progress
    readonly property real opacity: Math.max(0, Math.min(1, pop.progress))

    // The parent's visibility as it last reported it.
    property bool parentShown: pop.target.parent?.visible ?? true

    property Connections parentWatch: Connections {
        target: pop.target.parent

        function onVisibleChanged() {
            pop.parentShown = pop.target.parent.visible
        }
    }

    property Connections targetWatch: Connections {
        target: pop.target

        function onVisibleChanged() {
            if (!pop.target.visible)
                return
            if (pop.parentShown)
                spring.reset(0)
            else
                spring.snap()
        }
    }
}
