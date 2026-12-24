// SPDX-License-Identifier: GPL-3.0-or-later
//
// Deleting a collection removes only the collection, not its videos, and
// removing a folder only its place in the library, not its files.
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

    function askRemoveFolder(folder) {
        removeFolderDialog.folder = folder
        removeFolderDialog.open()
    }

    function openFolderPicker() {
        folderDialog.open()
    }

    VideoErrorAlert {
        objectName: "errorDialog"
        model: dialogs.model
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
        onAccepted: dialogs.model.removeCollection(deleteCollectionDialog.collectionId)
    }

    AlertDialog {
        id: removeFolderDialog

        property var folder: ({ id: "", name: "", path: "" })

        objectName: "removeFolderDialog"
        title: qsTr("Remove “%1” from the Library?").arg(removeFolderDialog.folder.name)
        message: qsTr("The videos in %1 leave the library, except those in another added folder. No file is deleted from your disk. Watching positions and chosen subtitles are kept, and come back when you add the folder again.")
            .arg(removeFolderDialog.folder.path)
        acceptText: qsTr("Remove Folder")
        acceptDestructive: true
        rejectText: qsTr("Cancel")
        onAccepted: dialogs.model.removeSource(removeFolderDialog.folder.id)
    }

    FolderDialog {
        id: folderDialog

        objectName: "folderDialog"
        title: qsTr("Add Video Folder")
        acceptLabel: qsTr("Add")

        onAccepted: dialogs.model.addFolders([selectedFolder])
    }
}
