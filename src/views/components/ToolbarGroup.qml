// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Niratan

Item {
    id: group

    // What the group floats over, for glass.
    property alias backdrop: capsule.backdrop
    default property alias buttons: row.data

    Ground.glass: capsule.onGlass

    implicitWidth: row.implicitWidth + 8
    implicitHeight: Theme.toolbarItemHeight

    GlassCapsule {
        id: capsule

        color: Theme.toolbarBackground
        anchors.fill: parent
    }

    Row {
        id: row

        anchors.centerIn: parent
        spacing: 2
    }
}
