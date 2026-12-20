// SPDX-License-Identifier: GPL-3.0-or-later
//
// The round glass button used for sheet close controls and reader tools,
// following NativeMac/NativeReuseViews.swift `NativeGlassCircleButton`. It is a
// circle of `diameter` filled with the card tint, a hairline primary-alpha
// stroke, and the named SF Symbol centred at `iconSize`; hover and press use
// the flat tones PageHeader.qml uses. Glass is solid, so the button draws no
// shadow.
//
// The button is keyboard reachable: Tab focuses it and Space, Return or Enter
// activate it. `accessibleName` names the Button role for screen readers.

import QtQuick
import Niratan

Item {
    id: iconButton

    property string icon
    property int diameter: 38
    property real iconSize: 16
    property string accessibleName
    property bool prominent: false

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
        color: iconButton.prominent ? Theme.accent : Theme.cardBackground
        border.width: 1
        border.color: Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.14)

        StateTint {
            active: !iconButton.prominent
            hovered: iconButton.hovered
            pressed: iconButton.pressed
            hoverColor: Theme.cardStroke
            pressColor: Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.16)
        }
    }

    Icon {
        anchors.centerIn: parent
        name: iconButton.icon
        size: iconButton.iconSize
        color: iconButton.prominent ? Theme.popupText : Theme.textPrimary
    }
}
