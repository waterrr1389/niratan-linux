// SPDX-License-Identifier: GPL-3.0-or-later
//
// The surface of a floating overlay. The drop shadow is a pair of offset fills
// so the software renderer draws it too; glass casts its own.
import QtQuick
import Niratan

Item {
    id: surface

    property real radius: Theme.floatingRadius
    property color color: Theme.cardBackground
    // Whether a popup in the window's overlay opens over rich content, where it is
    // glass over everything beneath the overlay.
    property bool overContent: false

    ContinuousRectangle {
        visible: !plate.onGlass
        anchors.fill: parent
        anchors.margins: Theme.floatingShadowMargins
        anchors.topMargin: Theme.floatingShadowTopMargin
        anchors.bottomMargin: Theme.floatingShadowBottomMargin
        radius: surface.radius + Theme.floatingShadowRadiusOutset
        color: Theme.shadow
        opacity: 0.35
    }
    ContinuousRectangle {
        visible: !plate.onGlass
        anchors.fill: parent
        anchors.bottomMargin: Theme.floatingContactShadowBottomMargin
        radius: surface.radius
        color: Theme.shadow
        opacity: 0.5
    }
    GlassPlate {
        id: plate

        textHeavy: true
        backdrop: surface.overContent
                  ? (surface.Window.window as ChromeWindow)?.surfaceItem ?? null : null
        anchors.fill: parent
        radius: surface.radius
        color: surface.color
        border.width: Theme.hairlineWidth
        border.color: Theme.cardStroke
    }
}
