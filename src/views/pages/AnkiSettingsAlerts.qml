// SPDX-License-Identifier: GPL-3.0-or-later
//
// The page connects the signals to view model commands. The root fills the page
// so the centred dialogs land in its middle.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import Niratan

Item {
    id: alerts

    property string errorText: ""

    signal fetchRequested
    signal defaultsRequested
    signal errorDismissed

    function openFetch() {
        fetchDialog.open();
    }

    function openDefaults() {
        defaultsDialog.open();
    }

    Dialog {
        id: fetchDialog

        modal: true
        anchors.centerIn: parent
        width: Theme.messageDialogWidth
        padding: Theme.spacingXl
        title: qsTr("Fetch from Anki?")

        contentItem: Label {
            text: qsTr("This will refresh decks and models while preserving mappings for fields that still exist.")
            color: Theme.textPrimary
            wrapMode: Text.WordWrap
        }

        footer: DialogButtonBox {
            Button {
                text: qsTr("Cancel")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
            Button {
                text: qsTr("OK")
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }
        }

        onAccepted: alerts.fetchRequested()
    }

    Dialog {
        id: defaultsDialog

        modal: true
        anchors.centerIn: parent
        width: Theme.messageDialogWidth
        padding: Theme.spacingXl
        title: qsTr("Apply defaults?")

        contentItem: Label {
            text: qsTr("This replaces mappings for fields defined by the selected note type. Other fields are preserved.")
            color: Theme.textPrimary
            wrapMode: Text.WordWrap
        }

        footer: DialogButtonBox {
            Button {
                text: qsTr("Cancel")
                DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            }
            Button {
                text: qsTr("Apply")
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }
        }

        onAccepted: alerts.defaultsRequested()
    }

    Dialog {
        id: errorDialog

        modal: true
        anchors.centerIn: parent
        width: Theme.messageDialogWidth
        padding: Theme.spacingXl
        title: qsTr("Error")
        visible: alerts.errorText.length > 0

        contentItem: Label {
            text: alerts.errorText
            color: Theme.textPrimary
            wrapMode: Text.WordWrap
        }

        footer: DialogButtonBox {
            Button {
                text: qsTr("OK")
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            }
        }

        onClosed: alerts.errorDismissed()
    }
}
