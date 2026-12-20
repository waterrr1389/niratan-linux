// SPDX-License-Identifier: GPL-3.0-or-later
//
// One subtitle offset editor, used for the primary and the secondary offset.
// The values and every change belong to the Inspector model.
//
// Object names: `namePrefix` followed by Back1000, Back50, Forward50,
// Forward1000, Value, Slider and OffsetField.

import QtQuick
import QtQuick.Controls
import Niratan
import NiratanStyle as Style

Column {
    id: editor

    required property string namePrefix
    required property string label
    required property string valueText
    required property bool neutral
    required property int sliderValue
    required property string inputText

    signal stepped(int step)
    signal sliderMoved(real value)
    signal inputEdited(string text)
    signal inputAccepted(string text)

    width: parent ? parent.width : 0

    Column {
        width: parent.width
        bottomPadding: Theme.compactRowPadding

        StepperDisplay {
            valueName: editor.namePrefix + "Value"
            valueText: editor.valueText
            neutral: editor.neutral
            decrements: [
                { name: editor.namePrefix + "Back1000", glyph: "chevron.left.2", help: qsTr("Back 1000 ms"), step: -1000 },
                { name: editor.namePrefix + "Back50", glyph: "chevron.left", help: qsTr("Back 50 ms"), step: -50 }
            ]
            increments: [
                { name: editor.namePrefix + "Forward50", glyph: "chevron.right", help: qsTr("Forward 50 ms"), step: 50 },
                { name: editor.namePrefix + "Forward1000", glyph: "chevron.right.2", help: qsTr("Forward 1000 ms"), step: 1000 }
            ]
            onStepped: step => editor.stepped(step)
        }

        Item {
            width: parent.width
            implicitHeight: slider.implicitHeight

            Style.Slider {
                id: slider

                objectName: editor.namePrefix + "Slider"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: Theme.compactRowPadding
                anchors.rightMargin: Theme.compactRowPadding
                small: true
                from: -10000
                to: 10000
                stepSize: 50
                snapMode: Slider.SnapAlways
                value: editor.sliderValue
                Accessible.name: editor.label
                onMoved: editor.sliderMoved(value)
            }
        }
    }

    FormDivider {}

    FormRow {
        glyph: "keyboard"
        label: editor.label

        InlineField {
            fieldName: editor.namePrefix + "OffsetField"
            fieldWidth: Theme.wideInlineFieldWidth
            glyph: "keyboard"
            text: editor.inputText
            onEdited: text => editor.inputEdited(text)
            onAccepted: text => editor.inputAccepted(text)
        }
    }
}
