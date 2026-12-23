// SPDX-License-Identifier: GPL-3.0-or-later
//
// Closing the alert clears the model's error.
import QtQuick
import Niratan

AlertDialog {
    id: alert

    required property LibraryViewModel model

    // Apart from an import's, the errors are one sentence that says what failed.
    title: alert.model.importError ? qsTr("Import Failed") : alert.model.error
    message: alert.model.importError ? alert.model.error : ""

    onClosed: alert.model.clearError()

    Connections {
        target: alert.model

        function onErrorChanged() {
            if (alert.model.error.length > 0)
                alert.open()
        }
    }
}
