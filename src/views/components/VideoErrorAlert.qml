// SPDX-License-Identifier: GPL-3.0-or-later
//
// Closing it clears the model's error.
import QtQuick
import Niratan

AlertDialog {
    id: alert

    required property VideoLibraryViewModel model

    title: qsTr("Video Not Available")
    message: alert.model.errorMessage

    onClosed: alert.model.clearError()

    Connections {
        target: alert.model

        function onErrorMessageChanged() {
            if (alert.model.errorMessage.length > 0)
                alert.open()
        }
    }
}
