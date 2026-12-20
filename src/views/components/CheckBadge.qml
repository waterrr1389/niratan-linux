// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Niratan

Item {
    id: badge

    property color tint: Theme.accent

    implicitWidth: Theme.checkBadgeSize
    implicitHeight: Theme.checkBadgeSize
    // Pops in when it is shown (PopIn.qml).
    scale: pop.scale
    opacity: pop.opacity

    PopIn {
        id: pop

        target: badge
    }

    Rectangle {
        anchors.centerIn: parent
        width: Theme.checkBadgeKnob
        height: Theme.checkBadgeKnob
        radius: width / 2
        color: Theme.knob
    }

    Icon {
        anchors.fill: parent
        size: Theme.checkBadgeSize
        name: "checkmark.circle.fill"
        color: badge.tint
    }
}
