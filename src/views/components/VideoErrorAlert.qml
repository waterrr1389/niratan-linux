// SPDX-License-Identifier: GPL-3.0-or-later
//
// Only its button and Escape answer the alert; a click beside it does not.
// Closing it clears the model's error.
import QtQuick
import QtQuick.Controls
import Niratan

AlertDialog {
    id: alert

    required property VideoLibraryViewModel model

    title: qsTr("Error")
    message: alert.model.errorMessage
    closePolicy: Popup.CloseOnEscape

    onClosed: alert.model.clearError()

    Connections {
        target: alert.model

        function onErrorMessageChanged() {
            if (alert.model.errorMessage.length > 0)
                alert.open()
        }
    }
}
