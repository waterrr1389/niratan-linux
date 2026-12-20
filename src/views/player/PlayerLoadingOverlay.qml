// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import Niratan

Rectangle {
    id: overlay

    objectName: "loadingOverlay"
    color: Theme.videoBackground

    Column {
        anchors.centerIn: parent
        spacing: Theme.spacingMd

        BusyIndicator {
            anchors.horizontalCenter: parent.horizontalCenter
            running: overlay.visible
        }

        StyledLabel {
            text: qsTr("Loading Video...")
            textStyle: Theme.calloutFont
            weight: Theme.weightMedium
            color: Theme.overlayForeground
            opacity: Theme.chromeOverlayTextOpacity
        }
    }
}
