// SPDX-License-Identifier: GPL-3.0-or-later
//
// The library's error alert, for any page that holds a LibraryViewModel: it
// opens when the model reports an error, titled "Import Failed" for an import
// error and "Error" otherwise, and clears the error when closed.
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
