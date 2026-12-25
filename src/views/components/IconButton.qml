// SPDX-License-Identifier: GPL-3.0-or-later
//
// The button is keyboard reachable: Tab focuses it and Space, Return or Enter
// activate it. `accessibleName` names it for screen readers and in its tooltip.
// `onGlass` leaves out the fill and ring, for a button on a glass plate, whose
// `ink` it takes.

import QtQuick
import QtQuick.Controls
import Niratan

Item {
    id: iconButton

    property string icon
    property int diameter: 38
    property real iconSize: 16
    property string accessibleName
    property bool prominent: false
    property bool onGlass: false
    property color ink: Theme.textPrimary
    // On, or its panel open; shown on glass, by the glyph alone.
    property bool active: false
    readonly property bool chosen: iconButton.active && iconButton.onGlass

    signal clicked()

    implicitWidth: diameter
    implicitHeight: diameter
    scale: press.scale

    PressMotion {
        id: press

        pressed: iconButton.pressed
    }

    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: accessibleName
    Accessible.focusable: true
    Accessible.onPressAction: iconButton.clicked()

    ToolTip.visible: iconButton.hovered && iconButton.accessibleName !== ""
    ToolTip.text: iconButton.accessibleName
    ToolTip.delay: Theme.tooltipDelay

    readonly property bool hovered: hoverHandler.hovered
    readonly property bool pressed: pressArea.pressed

    Keys.onPressed: function (event) {
        if (event.key === Qt.Key_Space || event.key === Qt.Key_Return
                || event.key === Qt.Key_Enter) {
            event.accepted = true
            iconButton.clicked()
        }
    }

    // Hover from a handler, which a surface taking hover above (a side
    // panel's InputShield) clears. Presses from an item rather than a TapHandler:
    // a handler's passive grab lets a press that a control above already
    // handles reach this button too, so a button under a panel fired.
    HoverHandler {
        id: hoverHandler
    }

    MouseArea {
        id: pressArea
        anchors.fill: parent
        onClicked: iconButton.clicked()
    }

    // The tints are translucent, so they lie over the opaque fill instead of
    // replacing it; otherwise a hovered button shows the page behind it.
    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: iconButton.prominent ? Theme.accent
             : iconButton.onGlass ? "transparent" : Theme.fills(Ground.glass).roundButton
        border.width: iconButton.onGlass ? 0 : 1
        border.color: Theme.fills(Ground.glass).roundButtonStroke

        StateTint {
            active: !iconButton.prominent
            hovered: iconButton.hovered
            pressed: iconButton.pressed
            hoverColor: iconButton.onGlass ? Qt.alpha(iconButton.ink, 0.10)
                                           : Theme.cardStroke
            pressColor: Qt.alpha(iconButton.ink, 0.16)
        }
    }

    Rectangle {
        anchors.fill: parent
        visible: iconButton.activeFocus && KeyboardFocus.cameByTab(iconButton)
        radius: width / 2
        color: "transparent"
        border.width: Theme.focusRingWidth
        // On the accent fill an accent ring would not show.
        border.color: iconButton.prominent ? Theme.textPrimary
                      : Theme.fills(iconButton.onGlass || iconButton.Ground.glass).focusRing
    }

    Icon {
        anchors.centerIn: parent
        name: iconButton.icon
        size: iconButton.iconSize
        chosen: iconButton.chosen
        color: iconButton.prominent ? Theme.prominentGlyph
             : iconButton.chosen ? Theme.fills(true).chosen : iconButton.ink
    }
}
