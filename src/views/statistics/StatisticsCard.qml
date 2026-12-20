// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Niratan

GlassSurface {
    id: card

    default property alias cardContent: body.data

    implicitWidth: frame.implicitWidth
    implicitHeight: frame.implicitHeight

    ColumnLayout {
        id: frame

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        spacing: 0

        ColumnLayout {
            id: body

            Layout.fillWidth: true
            Layout.margins: Theme.dashboardCardPadding
            spacing: Theme.dashboardCardContentSpacing
        }
    }
}
