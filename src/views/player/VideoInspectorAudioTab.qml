// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

Column {
    id: tab

    required property var model

    signal selectTrackRequested(string type, int id)
    signal audioDelayRequested(real seconds)

    spacing: Theme.panelSpacing

    Connections {
        target: tab.model

        function onAudioDelayRequested(seconds) {
            tab.audioDelayRequested(seconds)
        }
    }

    VideoInspectorTrackSection {
        sectionTitle: qsTr("Audio Track")
        type: "audio"
        emptyAfterOff: true
        tracks: tab.model.audioTracks
        onSelectTrackRequested: (type, id) => tab.selectTrackRequested(type, id)
    }

    VideoInspectorSection {
        sectionTitle: qsTr("Audio Timing")

        StepperDisplay {
            valueName: "inspectorAudioValue"
            valueText: tab.model.audioValueText
            neutral: tab.model.audioNeutral
            decrements: [{ name: "inspectorAudioMinus", glyph: "minus", help: qsTr("-0.5 s"), step: -0.5 }]
            increments: [{ name: "inspectorAudioPlus", glyph: "plus", help: qsTr("+0.5 s"), step: 0.5 }]
            onStepped: step => tab.model.stepAudioDelay(step)
        }

        FormDivider {}

        Column {
            width: parent ? parent.width : 0
            topPadding: Theme.spacingSm
            bottomPadding: Theme.spacingSm

            LinkButton {
                id: reset

                objectName: "inspectorAudioReset"
                small: true
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("Reset")
                enabled: !tab.model.audioNeutral
                onClicked: tab.model.setAudioDelay(0)
            }
        }
    }
}
