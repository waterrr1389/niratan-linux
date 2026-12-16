// SPDX-License-Identifier: GPL-3.0-or-later
//
// Progress bar in the Niratan control style, after the macOS linear progress
// indicator: a thin rounded track with an accent fill, or a sliding accent
// segment while indeterminate.
import QtQuick
import QtQuick.Templates as T
import Niratan

T.ProgressBar {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)

    contentItem: Item {
        id: content
        implicitWidth: Theme.progressBarWidth
        implicitHeight: Theme.progressTrackHeight
        clip: true

        // The fill animates a normalized position rather than its width, so a
        // resize moves it with the track instead of retargeting a width
        // animation. The Behavior starts after the first layout so the initial
        // fill does not grow from nothing.
        property bool settled: false
        property real shownPosition: control.position

        Component.onCompleted: settled = true

        Behavior on shownPosition {
            enabled: content.settled && !control.indeterminate
            NumberAnimation {
                duration: Theme.motionFast
                easing.type: Theme.easingState
            }
        }

        Rectangle {
            visible: !control.indeterminate
            x: control.mirrored ? parent.width - width : 0
            width: content.shownPosition * parent.width
            height: parent.height
            radius: height / 2
            color: Theme.accent
        }

        Rectangle {
            id: segment
            visible: control.indeterminate
            width: parent.width / Theme.progressBarSegmentDivisor
            height: parent.height
            radius: height / 2
            color: Theme.accent

            XAnimator on x {
                running: control.visible && control.indeterminate
                from: -segment.width
                to: segment.parent ? segment.parent.width : 0
                duration: Theme.motionIndeterminate
                easing.type: Theme.easingLoop
                loops: Animation.Infinite
            }
        }
    }

    background: Rectangle {
        implicitWidth: Theme.progressBarWidth
        implicitHeight: Theme.progressTrackHeight
        y: (control.height - height) / 2
        height: Theme.progressTrackHeight
        radius: height / 2
        color: Theme.trackBackground
    }
}
