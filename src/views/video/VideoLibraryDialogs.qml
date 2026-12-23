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

    required property VideoLibraryViewModel model

    function askDeleteCollection(collectionId) {
        deleteCollectionDialog.collectionId = collectionId
        deleteCollectionDialog.open()
    }

    function openFolderPicker() {
        folderDialog.open()
    }

    VideoErrorAlert {
        objectName: "errorDialog"
        model: dialogs.model
    }

    // As VideoErrorAlert, a click beside it does not answer it.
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
        onAccepted: dialogs.model.removeCollection(deleteCollectionDialog.collectionId)
    }

    FolderDialog {
        id: folderDialog

        objectName: "folderDialog"
        title: qsTr("Add Video Folder")
        acceptLabel: qsTr("Add")

        onAccepted: dialogs.model.addFolders([selectedFolder])
    }
}
