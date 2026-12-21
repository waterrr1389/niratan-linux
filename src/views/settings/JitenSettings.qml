// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Jiten account Words to Learn First reads. The key field is emptied once
// Jiten has accepted the key and never shows a stored one. It comes back, with
// the error, once Jiten refuses the stored key.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import Niratan

PanelScaffold {
    objectName: "settings-jiten"

    Component.onCompleted: account.refresh()

    JitenAccountViewModel {
        id: account

        onChanged: {
            if (account.connected)
                keyField.clear()
        }
    }

    FormSection {
        title: qsTr("Account")
        footer: account.connected
            ? qsTr("Right-click a video or a book to see its Words to Learn First.")
            : qsTr("Create a key in your <a href=\"https://jiten.moe/settings\">Jiten settings</a>, under Advanced.")

        FormRow {
            visible: !account.connected
            label: qsTr("API Key")

            TextField {
                id: keyField

                objectName: "jitenKeyField"
                Accessible.name: qsTr("API Key")
                placeholderText: "ak_…"
                selectByMouse: true
                echoMode: TextInput.Password
                onAccepted: account.connectAccount(keyField.text)
            }

            FormButton {
                objectName: "jitenConnectButton"
                text: qsTr("Connect")
                busy: account.busy
                enabled: !account.busy && keyField.text.trim().length > 0
                onClicked: account.connectAccount(keyField.text)
            }
        }

        FormRow {
            visible: account.connected
            label: qsTr("Connected")
            subtitle: account.knownWords < 0 ? "" : qsTr("%1 words known or learning").arg(account.knownWords.toLocaleString(Qt.locale(), "f", 0))

            FormButton {
                objectName: "jitenDisconnectButton"
                text: qsTr("Disconnect")
                destructive: true
                onClicked: account.disconnectAccount()
            }
        }

        FormDivider { visible: errorRow.visible }
        FormRow {
            id: errorRow

            visible: account.error.length > 0
            label: account.error
            glyph: "exclamationmark.triangle"
            glyphColor: Theme.popupDanger
        }
    }
}
