// SPDX-License-Identifier: GPL-3.0-or-later
//
// Capsule for search fields and toolbar groups, solid or, over a `backdrop`,
// glass (see GlassPlate). Keep content inside the rounded ends: the software renderer supports only a rectangular clip.

import QtQuick
import Niratan

Item {
    id: capsule

    readonly property real radius: height / 2
    readonly property int borderWidth: Theme.cardBorderWidth
    property color color: Theme.cardBackground
    property alias backdrop: plate.backdrop
    readonly property alias onGlass: plate.onGlass
    default property alias content: contentItem.data

    GlassPlate {
        id: plate

        anchors.fill: parent
        // Its content keeps the theme's colours.
        textHeavy: true
        radius: capsule.radius
        color: capsule.color
        border.width: capsule.borderWidth
        border.color: Theme.cardStroke
    }

    Item {
        id: contentItem

        anchors.fill: parent
        clip: true
    }
}
