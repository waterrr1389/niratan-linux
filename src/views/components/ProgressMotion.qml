// SPDX-License-Identifier: GPL-3.0-or-later
//
// The shown value of a determinate progress fill, shared by ProgressTrack and
// the style's ProgressBar. An isolated change of `value` springs `shown` to
// it (Smooth): a chapter finished, a goal met, one step. A value that changes
// again within motionFast of its last change is being driven (playback, a
// scrub, a held key, a drag), and `shown` follows it at once until it has
// rested for motionFast, so a fill never lags what drives it. The first
// value, including one bound in the same turn the owner is created, shows
// at once with no growth from 0. The owner derives its fill from `fraction`
// times its width, so a resize moves the fill with the track.
import QtQuick
import Niratan

QtObject {
    id: motion

    property real value: 0

    // The value the fill shows; owned by the spring.
    property real shown
    // `shown` kept within 0...1, for the fill's width.
    readonly property real fraction: Math.min(Math.max(motion.shown, 0), 1)

    Spring on shown {
        id: spring

        preset: Spring.Smooth
    }

    // False until the turn the owner was created in has ended.
    property bool armed: false
    // Wall time of the last change of `value`, in milliseconds.
    property real changedAt: 0

    function arm() {
        armed = true
    }

    onValueChanged: {
        const now = Date.now()
        const driven = now - changedAt < Theme.motionFast
        changedAt = now
        spring.to = value
        if (!armed || driven)
            spring.snap()
    }

    Component.onCompleted: {
        spring.to = value
        spring.snap()
        Qt.callLater(motion.arm)
    }
}
