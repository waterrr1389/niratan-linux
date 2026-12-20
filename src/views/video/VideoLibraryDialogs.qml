// SPDX-License-Identifier: GPL-3.0-or-later
//
// Deleting a collection removes only the collection, not its videos.
// The alerts are page-level overlays rather than Popups so their content stays
// inside the page's item tree.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Dialogs
import Niratan

Item {
    id: dialogs

    property var model

    signal foldersChosen(var folders)

    function showError(message) {
        if (message.length > 0) {
            errorDialog.visible = true
            errorDialog.forceActiveFocus()
        }
    }

    function askDeleteCollection(collectionId) {
        deleteCollectionDialog.collectionId = collectionId
        deleteCollectionDialog.visible = true
        deleteCollectionDialog.forceActiveFocus()
    }

    function openFolderPicker() {
        folderDialog.open()
    }

    Item {
        id: errorDialog

        objectName: "errorDialog"
        property string title: qsTr("Error")

        anchors.fill: parent
        z: 10
        visible: false
        focus: true

        function accept() {
            errorDialog.visible = false
            if (dialogs.model)
                dialogs.model.clearError()
        }

        Rectangle {
            anchors.fill: parent
            color: Theme.windowBackground
            opacity: Theme.alertScrimOpacity
        }

        // Keeps input off the library behind the alert; the card stays
        // interactive.
        InputShield {}

        AlertCard {
            title: errorDialog.title
            message: dialogs.model ? dialogs.model.errorMessage : ""

            FormButton {
                objectName: "errorDialogOk"
                text: qsTr("OK")
                prominent: true
                sizeToLabel: true
                onClicked: errorDialog.accept()
            }
        }

        Keys.onEscapePressed: errorDialog.accept()
    }

    Item {
        id: deleteCollectionDialog

        objectName: "deleteCollectionDialog"
        property string collectionId
        property string title: qsTr("Delete Collection?")

        anchors.fill: parent
        z: 10
        visible: false
        focus: true

        function accept() {
            if (dialogs.model && deleteCollectionDialog.collectionId.length > 0)
                dialogs.model.removeCollection(deleteCollectionDialog.collectionId)
            deleteCollectionDialog.visible = false
        }

        function reject() {
            deleteCollectionDialog.visible = false
        }

        Rectangle {
            anchors.fill: parent
            color: Theme.windowBackground
            opacity: Theme.alertScrimOpacity
        }

        // Keeps input off the library behind the confirmation.
        InputShield {}

        AlertCard {
            title: deleteCollectionDialog.title
            message: qsTr("This removes the collection but keeps its videos in your library.")

            FormButton {
                objectName: "cancelDeleteCollection"
                text: qsTr("Cancel")
                sizeToLabel: true
                onClicked: deleteCollectionDialog.reject()
            }

            FormButton {
                objectName: "confirmDeleteCollection"
                text: qsTr("Delete Collection")
                destructive: true
                sizeToLabel: true
                onClicked: deleteCollectionDialog.accept()
            }
        }

        Keys.onEscapePressed: deleteCollectionDialog.reject()
    }

    FolderDialog {
        id: folderDialog

        objectName: "folderDialog"
        title: qsTr("Add Video Folder")
        acceptLabel: qsTr("Add")

        onAccepted: dialogs.foldersChosen([selectedFolder])
    }

    // Laid out as the kit's AlertDialog; the trailing buttons are given as
    // children.
    component AlertCard: ContinuousRectangle {
        id: alertCard

        property string title
        property string message
        default property alias buttons: buttonRow.data

        anchors.centerIn: parent
        width: Math.min(Theme.alertWidth, parent.width - 2 * Theme.spacingLg)
        height: alertColumn.implicitHeight + 2 * Theme.alertPadding
        radius: Theme.cardRadius
        color: Theme.cardBackground
        border.width: Theme.hairlineWidth
        border.color: Theme.cardStroke

        Column {
            id: alertColumn

            anchors.fill: parent
            anchors.margins: Theme.alertPadding
            spacing: Theme.alertSpacing

            StyledLabel {
                width: parent.width
                text: alertCard.title
                textStyle: Theme.headlineFont
                wrapMode: Text.Wrap
            }

            StyledLabel {
                width: parent.width
                text: alertCard.message
                textFormat: Text.PlainText
                textStyle: Theme.footnoteFont
                secondary: true
                wrapMode: Text.Wrap
            }

            Row {
                id: buttonRow

                anchors.right: parent.right
                spacing: Theme.capsuleSpacing
            }
        }
    }
}
