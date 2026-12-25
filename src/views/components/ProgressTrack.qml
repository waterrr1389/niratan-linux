// SPDX-License-Identifier: GPL-3.0-or-later
//
// A determinate progress bar; `value` is clamped to 0...1. `onMedia` draws
// the track in translucent white for use over artwork.

import QtQuick
import Niratan

Item {
    id: track

    property real value: 0
    property bool onMedia: false
    property color trackColor: onMedia ? Qt.alpha(Theme.overlayForeground, Theme.mediaTrackOpacity)
                                       : Theme.fills(Ground.glass).track
    property color fillColor: Theme.accent

    readonly property real clampedValue: Math.min(Math.max(value, 0), 1)

    // The fill springs to a single change and follows a driven value at once
    // (ProgressMotion.qml).
    ProgressMotion {
        id: motion

        value: track.clampedValue
    }

    implicitHeight: Theme.progressTrackHeight

    Accessible.role: Accessible.ProgressBar

    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: track.trackColor
    }

    Rectangle {
        width: track.width * motion.fraction
        height: track.height
        radius: height / 2
        color: track.fillColor
        visible: motion.fraction > 0
    }
}
