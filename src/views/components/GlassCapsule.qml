// SPDX-License-Identifier: GPL-3.0-or-later
//
// Solid capsule for search fields and pickers. Keep content inside the
// rounded ends: the software renderer supports only a rectangular clip.

import QtQuick
import Niratan

Item {
    id: capsule

    readonly property real radius: height / 2
    readonly property int borderWidth: Theme.cardBorderWidth
    property color color: Theme.cardBackground
    default property alias content: contentItem.data

    ContinuousRectangle {
        anchors.fill: parent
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
