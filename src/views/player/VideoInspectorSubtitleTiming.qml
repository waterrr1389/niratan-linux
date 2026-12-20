// SPDX-License-Identifier: GPL-3.0-or-later
//
// Primary and secondary (mpv secondary-sub-delay) subtitle offsets. Every
// change goes through the Inspector model.

import QtQuick
import Niratan

VideoInspectorSection {
    id: section

    required property var model

    sectionTitle: qsTr("Subtitle Timing")
    footer: qsTr("Positive values delay subtitles; negative values show subtitles earlier.")

    VideoInspectorOffsetEditor {
        namePrefix: "inspectorSubtitle"
        label: qsTr("Offset (ms)")
        valueText: section.model.subtitleValueText
        neutral: section.model.subtitleMilliseconds === 0
        sliderValue: section.model.subtitleSliderMilliseconds
        inputText: section.model.subtitleInputText
        onStepped: step => section.model.stepSubtitleMilliseconds(step)
        onSliderMoved: value => section.model.setSubtitleSliderMilliseconds(value)
        onInputEdited: text => section.model.setSubtitleInput(text)
        onInputAccepted: text => {
            section.model.setSubtitleInput(text)
            section.model.commitSubtitleInput()
        }
    }

    FormDivider {}

    VideoInspectorOffsetEditor {
        namePrefix: "inspectorSecondary"
        label: qsTr("Secondary (ms)")
        valueText: section.model.secondaryValueText
        neutral: section.model.secondaryMilliseconds === 0
        sliderValue: section.model.secondarySliderMilliseconds
        inputText: section.model.secondaryInputText
        onStepped: step => section.model.stepSecondaryMilliseconds(step)
        onSliderMoved: value => section.model.setSecondarySliderMilliseconds(value)
        onInputEdited: text => section.model.setSecondaryInput(text)
        onInputAccepted: text => {
            section.model.setSecondaryInput(text)
            section.model.commitSecondaryInput()
        }
    }
}
