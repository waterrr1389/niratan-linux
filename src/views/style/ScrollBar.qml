// SPDX-License-Identifier: GPL-3.0-or-later
//
// Overlay scroll bar in the Niratan control style, after macOS overlay
// scrollers: a thin rounded thumb that appears while scrolling and fades out.
import QtQuick
import QtQuick.Templates as T
import Niratan

T.ScrollBar {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)

    padding: Theme.scrollBarPadding
    visible: control.policy !== T.ScrollBar.AlwaysOff
    minimumSize: orientation === Qt.Horizontal ? height / width : width / height

    contentItem: Rectangle {
        implicitWidth: !control.interactive ? Theme.scrollThumbThinWidth
                       : control.hovered || control.pressed ? Theme.scrollThumbHoverWidth
                                                            : Theme.scrollThumbWidth
        implicitHeight: implicitWidth
        radius: width / 2
        color: Theme.textSecondary
        opacity: 0.0

        states: State {
            name: "active"
            when: control.policy === T.ScrollBar.AlwaysOn || (control.active && control.size < 1.0)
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
