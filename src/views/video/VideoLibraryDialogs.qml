// SPDX-License-Identifier: GPL-3.0-or-later
//
// Deleting a collection removes only the collection, not its videos.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import Niratan

Item {
    id: dialogs

    property var model

    signal foldersChosen(var folders)

    function showError(message) {
        if (message.length > 0)
            errorDialog.open()
    }

    function askDeleteCollection(collectionId) {
        deleteCollectionDialog.collectionId = collectionId
        deleteCollectionDialog.open()
    }

    function openFolderPicker() {
        folderDialog.open()
    }

    // Only its button and Escape answer an alert; a click beside it does not.
    AlertDialog {
        id: errorDialog

        objectName: "errorDialog"
        title: qsTr("Error")
        message: dialogs.model ? dialogs.model.errorMessage : ""
        closePolicy: Popup.CloseOnEscape
        // Once it has faded, so the message stays readable until then.
        onClosed: {
            if (dialogs.model)
                dialogs.model.clearError()
        }
    }

    AlertDialog {
        id: deleteCollectionDialog

        property string collectionId

        objectName: "deleteCollectionDialog"
        title: qsTr("Delete Collection?")
        message: qsTr("This removes the collection but keeps its videos in your library.")
        acceptText: qsTr("Delete Collection")
        acceptDestructive: true
        rejectText: qsTr("Cancel")
        closePolicy: Popup.CloseOnEscape
        onAccepted: {
            if (dialogs.model)
                dialogs.model.removeCollection(deleteCollectionDialog.collectionId)
        }
    }

    FolderDialog {
        id: folderDialog

        objectName: "folderDialog"
        title: qsTr("Add Video Folder")
        acceptLabel: qsTr("Add")

        onAccepted: dialogs.foldersChosen([selectedFolder])
    }
}
