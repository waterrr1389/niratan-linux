// SPDX-License-Identifier: GPL-3.0-or-later
//
// Motion is a transform of the content, so the geometry stays where the layout
// put it. `entranceOffset` and `entranceOpacity` let a card add its entrance to
// the same transform.
import QtQuick
import Niratan

Item {
    id: pressable

    property bool interactive: true
    property real entranceOffset: 0
    property real entranceOpacity: 1
    default property alias content: body.data

    signal clicked()

    Accessible.role: pressable.interactive ? Accessible.Button : Accessible.Grouping

    HoverHandler {
        id: hoverHandler

        enabled: pressable.interactive
    }

    TapHandler {
        id: tapHandler

        enabled: pressable.interactive
        gesturePolicy: TapHandler.ReleaseWithinBounds
        onTapped: pressable.clicked()
    }

    CardLift {
        id: lift

        hovered: pressable.interactive && hoverHandler.hovered
        pressed: pressable.interactive && tapHandler.pressed
        hoverLift: Theme.cardHoverLift
        hoverScale: Theme.cardHoverScale
        pressScale: Theme.cardPressScale
    }

    Item {
        id: body

        width: pressable.width
        height: pressable.height
        opacity: pressable.entranceOpacity
        scale: lift.cardScale
        transform: Translate {
            y: pressable.entranceOffset + lift.offset
        }
    }
}
