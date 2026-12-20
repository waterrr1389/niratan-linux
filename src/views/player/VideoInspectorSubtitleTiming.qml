// SPDX-License-Identifier: GPL-3.0-or-later
//
// Subtitle Timing, following VideoInspectorView.swift
// `subtitleTimingSection`: the footer sentence and the primary offset editor
// with its `Offset (ms)` field. Below it, a Linux extension: the secondary
// subtitle's `Secondary (ms)` editor with the same steps, slider range
// and field (mpv's secondary-sub-delay). Every change goes through the
// Inspector model.
//
// Object names: the inspectorSubtitle* names of VideoInspectorOffsetEditor
// for the primary offset (inspectorSubtitleBack1000, inspectorSubtitleBack50,
// inspectorSubtitleForward50, inspectorSubtitleForward1000,
// inspectorSubtitleValue, inspectorSubtitleSlider,
// inspectorSubtitleOffsetField) and inspectorSecondary* for the secondary.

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
