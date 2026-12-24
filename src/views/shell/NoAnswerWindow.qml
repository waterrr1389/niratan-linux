// SPDX-License-Identifier: GPL-3.0-or-later
//
// Shown by a second start whose running copy does not answer. The process
// showing it has not touched the data folder and ends with this window.

import QtQuick
import QtQuick.Controls
import Niratan

ApplicationWindow {
    id: window

    readonly property int fittingHeight: content.implicitHeight + 2 * Theme.alertPadding

    width: Theme.dialogWidth
    height: window.fittingHeight
    minimumWidth: Theme.dialogWidth
    maximumWidth: Theme.dialogWidth
    minimumHeight: window.fittingHeight
    maximumHeight: window.fittingHeight
    title: "Niratan"
    color: Theme.windowBackground

    // Shown once the text has given the window its height.
    Component.onCompleted: {
        content.forceLayout()
        window.show()
    }

    Shortcut {
        sequences: [StandardKey.Cancel]
        onActivated: window.close()
    }

    Column {
        id: content

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.alertPadding
        spacing: Theme.alertSpacing

        StyledLabel {
            width: parent.width
            text: qsTr("Niratan is already running but does not respond")
            textStyle: Theme.headlineFont
            wrapMode: Text.Wrap
        }

        StyledLabel {
            width: parent.width
            text: qsTr("Wait a moment and start it again. If that does not help, end Niratan in System Monitor first; what it has not saved yet is lost.")
            textStyle: Theme.footnoteFont
            secondary: true
            wrapMode: Text.Wrap
        }

        FormButton {
            anchors.right: parent.right
            focus: true
            text: qsTr("OK")
            sizeToLabel: true
            prominent: true
            onClicked: window.close()
            Keys.onReturnPressed: window.close()
            Keys.onEnterPressed: window.close()
        }
    }
}
