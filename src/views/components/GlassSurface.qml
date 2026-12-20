// SPDX-License-Identifier: GPL-3.0-or-later
//
// Glass is a solid theme surface, with no blur, shadow or gradient.
//
// Qt Quick clips an item to its bounding rectangle, and a rounded mask needs a
// shader, which the software renderer used for review does not draw. The
// surface therefore clips rectangularly; the cards keep their content inside
// the radius with their own padding, so nothing reaches the corner notches.

import QtQuick
import Niratan

Item {
    id: surface

    property int cornerRadius: Theme.cardRadius
    readonly property int borderWidth: Theme.cardBorderWidth
    default property alias content: contentItem.data

    ContinuousRectangle {
        id: shape

        anchors.fill: parent
        radius: surface.cornerRadius
        color: Theme.cardBackground
        border.width: surface.borderWidth
        border.color: Theme.cardStroke
        clip: true

        Item {
            id: contentItem

            anchors.fill: parent
        }
    }
}
