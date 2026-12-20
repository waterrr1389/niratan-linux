// SPDX-License-Identifier: GPL-3.0-or-later
//
// Busy indicator in the Niratan control style, after the macOS spinning
// progress indicator: twelve spokes in the secondary label colour, fading
// around the circle while the wheel turns.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Niratan

T.BusyIndicator {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)

    padding: Theme.busyIndicatorPadding

    contentItem: Item {
        id: wheel

        readonly property int spokes: 12

        implicitWidth: Theme.busyIndicatorSize
        implicitHeight: Theme.busyIndicatorSize
        opacity: control.running ? 1 : 0

        Behavior on opacity {
            OpacityAnimator {
                duration: Theme.motionFast
                easing.type: Theme.easingStandard
            }
        }

        Repeater {
            model: wheel.spokes

            Rectangle {
                id: spoke

                required property int index

                x: (wheel.width - width) / 2
                y: 0
                width: Math.max(Theme.busyIndicatorSpokeMinimumWidth, wheel.width / Theme.busyIndicatorSpokeWidthDivisor)
                height: wheel.height * Theme.busyIndicatorSpokeLengthRatio
                radius: width / 2
                color: Theme.textSecondary
                opacity: 1 - spoke.index / wheel.spokes * 0.85
                transform: Rotation {
                    origin.x: spoke.width / 2
                    origin.y: wheel.height / 2
                    angle: -spoke.index * 360 / wheel.spokes
                }
            }
        }

        RotationAnimator on rotation {
            running: control.running && control.visible
            from: 0
            to: 360
            duration: Theme.motionSpin
            easing.type: Theme.easingLoop
            loops: Animation.Infinite
        }
    }
}
