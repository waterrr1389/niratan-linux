// SPDX-License-Identifier: GPL-3.0-or-later
//
// A small card at the foot of a page that says what an import is doing, while
// the page stays usable. Shown while `text` is not empty.
import QtQuick
import QtQuick.Controls
import Niratan
import NiratanStyle

Item {
    id: status

    property string text
    // Kept through the fade, when the text is already gone.
    property string shownText

    signal cancelRequested()

    onTextChanged: if (status.text !== "") status.shownText = status.text

    anchors.horizontalCenter: parent.horizontalCenter
    anchors.bottom: parent.bottom
    anchors.bottomMargin: Theme.spacingXl
    width: content.width + 2 * Theme.spacingLg
    height: content.height + 2 * Theme.spacingSm
    enabled: status.text !== ""
    visible: status.text !== "" || reveal.progress > 0
    opacity: Math.min(1, reveal.progress)
    transform: RevealTranslate {
        id: reveal

        shown: status.text !== ""
        distance: Theme.spacingSm
    }

    InputShield {}

    FloatingBackground {
        anchors.fill: parent
    }

    Row {
        id: content

        anchors.centerIn: parent
        spacing: Theme.spacingMd

        BusyIndicator {
            anchors.verticalCenter: parent.verticalCenter
            running: status.visible
        }

        StyledLabel {
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(implicitWidth, Theme.unavailableWidth)
            text: status.shownText
            textFormat: Text.PlainText
            monospacedDigits: true
            elide: Text.ElideMiddle
        }

        FormButton {
            anchors.verticalCenter: parent.verticalCenter
            sizeToLabel: true
            text: qsTr("Cancel")
            onClicked: status.cancelRequested()
        }
    }
}
