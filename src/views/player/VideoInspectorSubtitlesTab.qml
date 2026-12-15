// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Inspector's Subtitles tab, following VideoInspectorView.swift
// `subtitlesTab`, `subtitleSourcesSection`, `subtitleTrackDetail`,
// `subtitleTimingSection` and `subtitleAppearanceSection`.
//
// Subtitle Track lists `Off` first, then the subtitle rows with the codec or
// `External Subtitles · codec` detail; `Open Subtitles` opens a file dialog and
// hands the chosen file to the page. There is no online `Find Subtitles` row
// (Decision). Subtitle Timing steps the delay by 50/1000 ms, follows the
// slider and the `Offset (ms)` field, all through the Inspector model whose
// requests reach the page as this tab's signals. Subtitle Appearance writes
// the stored `videoSubtitle*` keys directly through the engine; Restore
// Defaults writes UserConfig's appearance defaults. The mask rows are not
// drawn (Decision).
//
// Secondary Subtitles is a Linux extension (Niratan 609d2d7 has no secondary
// subtitle UI) drawn like Subtitle Track: Off and every subtitle track with
// the same rows and details, the current primary disabled, then Open
// Secondary Subtitles… with its own file dialog and the stored
// videoSecondarySubtitleVisible switch. Choices go straight to the engine,
// which shows the track as mpv's secondary-sid and remembers it; the
// secondary offset row in Subtitle Timing reaches the engine the same way.
//
// Object names: inspectorChoiceRow (repeated; rowType "secondary" in the
// secondary list), inspectorOpenSubtitles, inspectorSubtitleFileDialog,
// inspectorOpenSecondarySubtitles, inspectorSecondarySubtitleFileDialog,
// inspectorSecondarySubtitlesVisible, inspectorOpenTranscript, and those of
// VideoInspectorSubtitleTiming and VideoInspectorSubtitleAppearance.

import QtQuick
import QtQuick.Dialogs
import Niratan

Column {
    id: tab

    required property var model
    required property var engine

    signal selectTrackRequested(string type, int id)
    signal subtitleDelayRequested(real seconds)
    signal openSubtitleFileRequested(var file)
    signal openTranscriptRequested()

    spacing: Theme.panelSpacing

    Connections {
        target: tab.model

        function onSubtitleDelayRequested(seconds) {
            tab.subtitleDelayRequested(seconds)
        }

        function onSecondaryDelayRequested(seconds) {
            tab.engine.secondarySubtitleDelay = seconds
        }
    }

    Connections {
        target: tab.engine

        function onSecondarySubtitleDelayChanged() {
            tab.model.setSecondaryDelay(tab.engine.secondarySubtitleDelay)
        }
    }

    Component.onCompleted: tab.model.setSecondaryDelay(tab.engine.secondarySubtitleDelay)

    VideoInspectorTrackSection {
        id: tracks

        sectionTitle: qsTr("Subtitle Track")
        type: "sub"
        tracks: tab.model.subtitleTracks
        onSelectTrackRequested: (type, id) => tab.selectTrackRequested(type, id)

        FormDivider {}

        Column {
            width: parent ? parent.width : 0
            padding: Theme.compactSectionPadding

            ChipButton {
                id: openButton

                objectName: "inspectorOpenSubtitles"
                width: parent.width - parent.leftPadding - parent.rightPadding
                implicitHeight: Theme.largeChipHeight
                glyph: "plus"
                text: qsTr("Open Subtitles")
                onClicked: subtitleDialog.open()
            }
        }
    }

    VideoInspectorTrackSection {
        sectionTitle: qsTr("Secondary Subtitles")
        type: "secondary"
        tracks: tab.model.secondarySubtitleTracks
        onSelectTrackRequested: (type, id) => tab.engine.selectSecondarySubtitleTrack(id)

        FormDivider {}

        Column {
            width: parent ? parent.width : 0
            padding: Theme.compactSectionPadding

            ChipButton {
                objectName: "inspectorOpenSecondarySubtitles"
                width: parent.width - parent.leftPadding - parent.rightPadding
                implicitHeight: Theme.largeChipHeight
                glyph: "plus"
                text: qsTr("Open Secondary Subtitles…")
                onClicked: secondaryDialog.open()
            }
        }

        FormDivider {}

        FormToggleRow {
            objectName: "inspectorSecondarySubtitlesVisible"
            label: qsTr("Show Secondary Subtitles")
            checked: tab.engine.videoSettings.videoSecondarySubtitleVisible !== false
            onToggled: value => tab.engine.changeVideoSetting("videoSecondarySubtitleVisible", value)
        }
    }

    VideoInspectorSubtitleTiming {
        model: tab.model
    }

    VideoInspectorSubtitleAppearance {
        engine: tab.engine
    }

    VideoInspectorSection {
        sectionTitle: qsTr("Transcript")

        FormRow {
            objectName: "inspectorOpenTranscript"
            glyph: "text.alignleft"
            label: qsTr("Open Transcript")
            clickable: true
            onTapped: clicked()

            signal clicked()

            onClicked: tab.openTranscriptRequested()

            Icon {
                name: "chevron.right"
                size: Theme.tinyGlyphSize
                color: Theme.textTertiary
            }
        }
    }

    FileDialog {
        id: subtitleDialog

        objectName: "inspectorSubtitleFileDialog"
        title: qsTr("Open Subtitles")
        nameFilters: [qsTr("Subtitle files (*.srt *.ass *.ssa *.vtt)"), qsTr("All files (*)")]
        onAccepted: tab.openSubtitleFileRequested(selectedFile)
    }

    FileDialog {
        id: secondaryDialog

        objectName: "inspectorSecondarySubtitleFileDialog"
        title: qsTr("Open Secondary Subtitles")
        nameFilters: [qsTr("Subtitle files (*.srt *.ass *.ssa *.vtt)"), qsTr("All files (*)")]
        onAccepted: tab.engine.loadSecondarySubtitle(selectedFile)
    }
}
