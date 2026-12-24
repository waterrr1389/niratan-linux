// SPDX-License-Identifier: GPL-3.0-or-later
//
// A modal alert with a headline title, an optional text field, a secondary
// message and trailing buttons.
//
// `acceptText` names the default button, which calls accept(); a non-empty
// `rejectText` adds a cancel button that calls reject(). With `hasField` a
// text field is shown; `fieldName` is its object name and `fieldText` its
// text; `selectFieldOnOpen` selects it on open, so typing replaces it.
// Return accepts from the field and answers with the button the keyboard is on,
// never with a destructive one; the only button of a message has the keyboard
// from the start. Escape rejects (or closes an alert without
// cancel).

import QtQuick
import QtQuick.Controls
import Niratan

Dialog {
    id: alert

    property string message
    property string acceptText: qsTr("OK")
    property string rejectText
    property bool acceptDestructive: false
    property bool hasField: false
    // Select the field's text once it is focused, so typing replaces it.
    property bool selectFieldOnOpen: false
    property alias fieldText: field.text
    property alias fieldName: field.objectName
    property alias fieldPlaceholder: field.placeholderText
    // Does what accepting asks for with the field's text and returns "", or why
    // it cannot; the alert then stays open and says so under the field.
    property var submit: null
    property string fieldError

    // Whether the alert still takes an answer. Its buttons stay on screen while
    // it fades out, and a second click there must not answer again.
    property bool answerable: false
    onAboutToShow: {
        alert.answerable = true
        alert.fieldError = ""
    }
    onAboutToHide: alert.answerable = false

    function acceptOnce(): void {
        if (!alert.answerable)
            return
        alert.fieldError = alert.submit ? alert.submit(field.text) : ""
        if (alert.fieldError === "")
            alert.accept()
    }

    function rejectOnce(): void {
        if (alert.answerable)
            alert.reject()
    }

    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    width: Math.min(Theme.alertWidth, parent ? parent.width : Theme.alertWidth)
    padding: Theme.alertPadding
    topPadding: Theme.alertPadding
    bottomPadding: Theme.alertPadding
    focus: true

    // The field takes focus as soon as the dialog shows, not when its enter
    // transition ends, so keys typed during the fade are not lost.
    onVisibleChanged: {
        if (alert.visible && alert.hasField) {
            field.forceActiveFocus()
            if (alert.selectFieldOnOpen)
                field.selectAll()
        } else if (alert.visible && alert.rejectText === "" && !alert.acceptDestructive) {
            acceptButton.forceActiveFocus()
        }
    }

    background: DialogCard {}

    header: null
    footer: null

    contentItem: Column {
        spacing: Theme.alertSpacing

        StyledLabel {
            width: parent.width
            visible: alert.title !== ""
            text: alert.title
            textStyle: Theme.headlineFont
            wrapMode: Text.Wrap
        }

        StyledLabel {
            width: parent.width
            visible: alert.message !== ""
            text: alert.message
            textFormat: Text.PlainText
            textStyle: Theme.footnoteFont
            secondary: true
            wrapMode: Text.Wrap
        }

        TextField {
            id: field

            width: parent.width
            visible: alert.hasField
            implicitHeight: Theme.fieldHeight
            leftPadding: Theme.fieldPaddingHorizontal
            rightPadding: Theme.fieldPaddingHorizontal
            font.pixelSize: Theme.bodyFont.pixelSize
            color: Theme.textPrimary
            placeholderTextColor: Theme.textTertiary
            onAccepted: alert.acceptOnce()

            background: ContinuousRectangle {
                radius: Theme.controlRadius
                color: Theme.fieldBackground
                border.width: field.activeFocus ? Theme.focusRingWidth : Theme.hairlineWidth
                border.color: field.activeFocus ? Theme.accent : Theme.controlStroke
            }
        }

        FormError {
            width: parent.width
            text: alert.fieldError
        }

        Row {
            anchors.right: parent.right
            spacing: Theme.capsuleSpacing

            FormButton {
                visible: alert.rejectText !== ""
                text: alert.rejectText
                sizeToLabel: true
                onClicked: alert.rejectOnce()
                Keys.onReturnPressed: alert.rejectOnce()
                Keys.onEnterPressed: alert.rejectOnce()
            }

            FormButton {
                id: acceptButton

                text: alert.acceptText
                sizeToLabel: true
                prominent: !alert.acceptDestructive
                destructive: alert.acceptDestructive
                onClicked: alert.acceptOnce()
                Keys.enabled: !alert.acceptDestructive
                Keys.onReturnPressed: alert.acceptOnce()
                Keys.onEnterPressed: alert.acceptOnce()
            }
        }
    }
}
