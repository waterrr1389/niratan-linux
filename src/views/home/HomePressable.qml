// SPDX-License-Identifier: GPL-3.0-or-later
//
// Something on the Home page that opens what it shows: a card or one entry of
// a card. It moves as a book card does (CardLift with the book card's hover
// lift, hover scale and press scale; no shadow, as the posters), drawn by a
// transform of its content, so its geometry stays where the layout put it.
// While not `interactive` it neither lifts nor reports clicks.
//
// `entranceOffset` and `entranceOpacity` let a card add its entrance to the
// same transform.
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
