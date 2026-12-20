// SPDX-License-Identifier: GPL-3.0-or-later
//
// The surface of a floating overlay (menu, pop-up list, tool tip, dialog): the
// card fill with a hairline and a soft drop shadow, as macOS draws menus and
// sheets. The shadow is a blurred-looking pair of offset fills so the software
// renderer draws it too. All three share ContinuousRectangle's continuous
// corners, the dialogs' and pop-ups' shape.
import QtQuick
import Niratan

Item {
    id: surface

    property real radius: Theme.floatingRadius
    property color color: Theme.cardBackground

    ContinuousRectangle {
        anchors.fill: parent
        anchors.margins: Theme.floatingShadowMargins
        anchors.topMargin: Theme.floatingShadowTopMargin
        anchors.bottomMargin: Theme.floatingShadowBottomMargin
        radius: surface.radius + Theme.floatingShadowRadiusOutset
        color: Theme.shadow
        opacity: 0.35
    }
    ContinuousRectangle {
        anchors.fill: parent
        anchors.bottomMargin: Theme.floatingContactShadowBottomMargin
        radius: surface.radius
        color: Theme.shadow
        opacity: 0.5
    }
    ContinuousRectangle {
        anchors.fill: parent
        radius: surface.radius
        color: surface.color
        border.width: Theme.hairlineWidth
        border.color: Theme.cardStroke
    }
}
