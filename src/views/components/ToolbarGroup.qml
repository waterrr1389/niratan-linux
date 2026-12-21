// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Niratan

Item {
    id: group

    default property alias buttons: row.data

    implicitWidth: row.implicitWidth + 8
    implicitHeight: Theme.toolbarItemHeight

    GlassCapsule {
        color: Theme.toolbarBackground
        anchors.fill: parent
    }

    Row {
        id: row

        anchors.centerIn: parent
        spacing: 2
    }
}
