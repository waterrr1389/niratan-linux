// SPDX-License-Identifier: GPL-3.0-or-later
//
// A message in the middle of a sheet with the buttons that lead on from it.
import QtQuick
import Niratan

Column {
    property alias text: label.text
    property alias messageName: label.objectName
    default property alias buttons: buttonRow.data

    anchors.centerIn: parent
    width: parent?.width ?? 0
    spacing: Theme.spacingLg

    StyledLabel {
        id: label

        x: Theme.formPaddingHorizontal
        width: parent.width - 2 * x
        secondary: true
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
    }

    Row {
        id: buttonRow

        anchors.horizontalCenter: parent.horizontalCenter
        spacing: Theme.spacingSm
    }
}
