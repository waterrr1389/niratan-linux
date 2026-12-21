// SPDX-License-Identifier: GPL-3.0-or-later
//
// A thin bar over the content's edge that shows while the content scrolls or
// the pointer is on it. The bar takes the pointer over the hovered thumb's
// width, so a thin thumb is as easy to catch as a wide one. In a RoundedBody
// it stays clear of the surface's corners.
import QtQuick
import QtQuick.Templates as T
import Niratan

T.ScrollBar {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    // Without the corners' share of the padding, which follows the height.
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + 2 * Theme.scrollBarPadding)

    // How much of each end of the bar the surface's corner takes. Adds up
    // positions instead of mapping them, so that it follows every change of
    // layout and ignores the slide of a page or panel.
    readonly property var cornerInsets: {
        const none = { top: 0, bottom: 0 }
        if (control.orientation === Qt.Horizontal)
            return none
        let x = 0
        let y = 0
        for (let item = control; item; item = item.parent) {
            const body = item as RoundedBody
            if (body) {
                // Half the padding, so the thumb keeps off the curve as well.
                const side = body.width - x - control.width + Theme.scrollBarPadding / 2
                const below = body.height - y - control.height + body.anchors.bottomMargin
                const depth = ContinuousCorners.depth(body.radius, side)
                return { top: body.roundedTop ? Math.max(0, depth - y) : 0,
                         bottom: Math.max(0, depth - below) }
            }
            x += item.x
            y += item.y
        }
        return none
    }

    padding: Theme.scrollBarPadding
    topPadding: Theme.scrollBarPadding + control.cornerInsets.top
    bottomPadding: Theme.scrollBarPadding + control.cornerInsets.bottom
    hoverEnabled: true
    visible: control.policy !== T.ScrollBar.AlwaysOff
    minimumSize: Math.min(1, Theme.scrollThumbMinimumLength
                             / Math.max(1, orientation === Qt.Horizontal ? width : height))

    contentItem: Item {
        id: handle

        implicitWidth: Theme.scrollThumbHoverWidth
        implicitHeight: Theme.scrollThumbHoverWidth
        opacity: 0.0

        Rectangle {
            readonly property bool horizontal: control.orientation === Qt.Horizontal
            property real thickness: control.interactive && (control.hovered || control.pressed)
                                     ? Theme.scrollThumbHoverWidth : Theme.scrollThumbWidth

            // Against the content's edge; it widens inwards.
            x: horizontal || control.mirrored ? 0 : handle.width - width
            y: horizontal ? handle.height - height : 0
            width: horizontal ? handle.width : thickness
            height: horizontal ? thickness : handle.height
            radius: thickness / 2
            color: Theme.textSecondary

            Behavior on thickness {
                NumberAnimation { duration: Theme.motionFast; easing.type: Theme.easingStandard }
            }
        }

        states: State {
            name: "active"
            when: control.active && control.size < 1.0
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
