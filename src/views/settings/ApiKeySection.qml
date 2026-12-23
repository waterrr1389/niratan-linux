// SPDX-License-Identifier: GPL-3.0-or-later
//
// An account opened with an API key (KeyAccountViewModel). The key field is
// emptied once the site has accepted the key and never shows a stored one. It
// comes back, with the error, once the site refuses the stored key.
// `namePrefix` begins the object names, for tests.

import QtQuick
import QtQuick.Controls
import Niratan

FormSection {
    id: keySection

    required property var account
    required property string namePrefix
    // What to read while there is no account, such as where to make a key.
    property string connectHint
    property string connectedHint
    property string connectedDetail
    property alias placeholderText: keyField.placeholderText

    title: qsTr("Account")
    footer: keySection.account.connected ? keySection.connectedHint : keySection.connectHint

    Component.onCompleted: keySection.account.refresh()

    Connections {
        target: keySection.account

        function onChanged() {
            if (keySection.account.connected)
                keyField.clear()
        }
    }

    FormRow {
        visible: !keySection.account.connected
        label: qsTr("API Key")

        TextField {
            id: keyField

            objectName: keySection.namePrefix + "KeyField"
            anchors.verticalCenter: parent.verticalCenter
            Accessible.name: qsTr("API Key")
            selectByMouse: true
            echoMode: TextInput.Password
            onAccepted: keySection.account.connectAccount(keyField.text)
        }

        FormButton {
            objectName: keySection.namePrefix + "ConnectButton"
            text: qsTr("Connect")
            busy: keySection.account.busy
            enabled: !keySection.account.busy && keyField.text.trim().length > 0
            onClicked: keySection.account.connectAccount(keyField.text)
        }
    }

    FormRow {
        visible: keySection.account.connected
        label: qsTr("Connected")
        subtitle: keySection.connectedDetail

        FormButton {
            objectName: keySection.namePrefix + "DisconnectButton"
            text: qsTr("Disconnect")
            destructive: true
            onClicked: keySection.account.disconnectAccount()
        }
    }

    FormDivider { visible: errorRow.visible }
    FormRow {
        id: errorRow

        visible: keySection.account.error.length > 0
        label: keySection.account.error
        glyph: "exclamationmark.triangle"
        glyphColor: Theme.popupDanger
    }
}
