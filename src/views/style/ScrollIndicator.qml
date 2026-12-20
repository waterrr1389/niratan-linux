// SPDX-License-Identifier: GPL-3.0-or-later
//
// Non-interactive scroll indicator in the Niratan control style: the overlay
// scroll bar's thumb, thinner.
import QtQuick
import QtQuick.Templates as T
import Niratan

T.ScrollIndicator {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)

    padding: Theme.scrollIndicatorPadding

    contentItem: Rectangle {
        implicitWidth: Theme.scrollIndicatorThickness
        implicitHeight: Theme.scrollIndicatorThickness
        radius: width / 2
        color: Theme.textSecondary
        visible: control.size < 1.0
        opacity: 0.0

        states: State {
            name: "active"
            when: control.active
            PropertyChanges { control.contentItem.opacity: 0.75 }
        }
        transitions: [
            Transition {
                to: "active"
                NumberAnimation {
                    target: control.contentItem
                    property: "opacity"
                    duration: Theme.motionFast
                    easing.type: Theme.easingStandard
                }
            },
            Transition {
                from: "active"
                SequentialAnimation {
                    PauseAnimation { duration: Theme.motionScrollDwell }
                    NumberAnimation {
                        target: control.contentItem
                        property: "opacity"
                        duration: Theme.motionScrollFade
                        easing.type: Theme.easingExit
                    }
                }
            }
        ]
    }
}
