// SPDX-License-Identifier: GPL-3.0-or-later
//
// Closing the alert clears the model's error.
import QtQuick
import Niratan

AlertDialog {
    id: alert

    required property LibraryViewModel model

    title: alert.model.importError ? qsTr("Import Failed") : qsTr("Error")
    message: alert.model.error

    onClosed: alert.model.clearError()

    Connections {
        target: alert.model

        function onErrorChanged() {
            if (alert.model.error.length > 0)
                alert.open()
        }
    }
}
