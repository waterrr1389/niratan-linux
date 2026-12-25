// SPDX-License-Identifier: GPL-3.0-or-later
//
// The playback-speed popup. A custom value accepts a comma as the decimal
// separator; a value that is not a number resets to the current label.
// Committing emits `speedChangeRequested`.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Niratan

GlassPlate {
    id: panel

    objectName: "speedPanel"

    property real speed: 1
    property string inputText: ""

    readonly property string currentLabel: panel.label(panel.speed)
    readonly property var presets: [0.25, 0.5, 1.0, 1.5, 2.0, 3.0, 4.0, 5.0]
    readonly property real sliderValue: Math.min(5, Math.max(0.3, panel.normalized(panel.speed)))

    textHeavy: true
    implicitWidth: Theme.speedPanelWidth
    implicitHeight: column.implicitHeight
    color: Theme.floatingBackground
    radius: Theme.speedPanelRadius
    border.width: Theme.cardBorderWidth
    border.color: Theme.floatingStroke

    signal speedChangeRequested(real value)

    Component.onCompleted: inputText = panel.label(panel.speed)

    onSpeedChanged: inputText = panel.label(panel.speed)

    function normalized(value) {
        return PlayerSpeed.normalized(value)
    }

    function label(value) {
        return PlayerSpeed.label(value)
    }

    function isPresetSelected(value) {
        return Math.abs(panel.normalized(panel.speed) - panel.normalized(value)) < 0.001
    }

    function setSpeed(value) {
        const normalizedValue = panel.normalized(value)
        inputText = panel.label(normalizedValue)
        panel.speedChangeRequested(normalizedValue)
    }

    function commitInput() {
        const text = String(panel.inputText).trim().replace(/,/g, ".")
        if (text.length === 0) {
            inputText = panel.label(panel.speed)
            return
        }
        const value = Number(text)
        if (isNaN(value)) {
            inputText = panel.label(panel.speed)
            return
        }
        panel.setSpeed(value)
    }

    // The panel hangs over the stage: clicks, hover and the wheel its
    // controls do not use stop here instead of toggling playback or setting
    // the volume beneath.
    InputShield {}

    Column {
        id: column

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        padding: Theme.speedPanelPadding
        spacing: Theme.speedPanelSpacing

        readonly property real contentWidth: width - leftPadding - rightPadding

        RowLayout {
            width: column.contentWidth
            spacing: Theme.spacingSm

            StyledLabel {
                Layout.fillWidth: true
                text: qsTr("Playback Speed")
                textStyle: Theme.headlineFont
            }

            StyledLabel {
                text: panel.currentLabel
                textStyle: Theme.calloutFont
                secondary: true
                monospacedDigits: true
            }
        }

        GridLayout {
            width: column.contentWidth
            columns: 4
            columnSpacing: Theme.speedPresetSpacing
            rowSpacing: Theme.speedPresetSpacing

            Repeater {
                model: panel.presets

                delegate: ChipButton {
                    id: preset

                    required property var modelData

                    objectName: "speedPreset"
                    onGlass: Ground.glass
                    readonly property real speedValue: preset.modelData

                    // The row is shared equally, whatever the label's width.
                    Layout.fillWidth: true
                    Layout.preferredWidth: 0
                    focusPolicy: Qt.NoFocus
                    selected: panel.isPresetSelected(preset.modelData)
                    text: panel.label(preset.modelData) + "×"
                    onClicked: panel.setSpeed(preset.modelData)
                }
            }
        }

        RowLayout {
            width: column.contentWidth
            spacing: Theme.spacingSm

            Slider {
                id: speedSlider

                objectName: "speedSlider"
                Layout.fillWidth: true
                focusPolicy: Qt.NoFocus
                from: 0.3
                to: 5.0
                stepSize: 0.1
                value: panel.sliderValue
                onMoved: panel.setSpeed(speedSlider.value)
            }

            InlineField {
                fieldName: "speedInput"
                text: panel.inputText
                suffix: "×"
                Accessible.name: qsTr("Custom playback speed")
                onEdited: value => panel.inputText = value
                onAccepted: panel.commitInput()
            }
        }
    }
}
