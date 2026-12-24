// SPDX-License-Identifier: GPL-3.0-or-later
//
// Why a word's audio did not play, at the bottom of the results it belongs to.
import QtQuick
import QtQuick.Controls
import Niratan

Label {
    id: label

    // The colour of the results it lies over.
    required property color surfaceColor

    anchors.horizontalCenter: parent.horizontalCenter
    anchors.bottom: parent.bottom
    width: Math.min(label.implicitWidth, parent.width)
    elide: Text.ElideRight
    padding: Theme.spacingSm
    color: Theme.popupDanger
    background: Rectangle {
        color: label.surfaceColor
    }
}
