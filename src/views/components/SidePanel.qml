// SPDX-License-Identifier: GPL-3.0-or-later
//
// A rounded panel floating at the side of a page. While `open` turns true it
// slides in from beyond its edge and fades in; it leaves the same way. Its
// owner places it and gives it its size, colour, corner radius and stroke, and
// the `backdrop` it is glass over, where it has one.

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

GlassPlate {
    id: panel

    default property alias content: contentItem.data

    textHeavy: true

    // Whether the page shows this panel now.
    property bool open: false
    // Qt.LeftEdge or Qt.RightEdge, the side it slides from.
    property int edge: Qt.RightEdge
    // The gap between the open panel and that side, which it also crosses.
    required property real edgeInset
    // How far the content that scrolls keeps from the panel's sides.
    required property real contentInset
    // The strip the content area leaves free above the panel's bottom edge.
    readonly property real clipInset: contentItem.clipInset

    // The panel's own place is the open one and the slide lives in the
    // translate offset, so a window resize never retargets the motion. One
    // spring drives the slide and the fade, so closing or reopening halfway
    // turns around from where the panel is. A closing panel keeps its content
    // until it has faded and takes no input meanwhile.
    opacity: Math.min(1, reveal.progress)
    visible: panel.open || reveal.progress > 0
    enabled: panel.open
    transform: [
        RevealTranslate {
            id: reveal

            shown: panel.open
        },
        // Held at the open place, so the spring's overshoot never shows as a
        // bounce on a surface this tall.
        Translate {
            x: (1 - Math.min(1, reveal.progress)) * (panel.width + panel.edgeInset)
               * (panel.edge === Qt.LeftEdge ? -1 : 1)
        }
    ]

    // Content takes input first, and the clicks, hover and wheel it does not
    // use stop here instead of reaching the page underneath.
    InputShield {}

    RoundedBody {
        id: contentItem

        anchors.fill: parent
        anchors.bottomMargin: clipInset
        radius: panel.radius
        contentInset: panel.contentInset
    }
}
