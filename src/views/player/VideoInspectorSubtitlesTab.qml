// SPDX-License-Identifier: GPL-3.0-or-later
//
// Subtitle Timing goes through the Inspector model, whose requests reach the
// page as this tab's signals. Subtitle Appearance writes the stored
// `videoSubtitle*` keys directly through the engine. Secondary subtitle
// choices go straight to the engine, which shows the track as mpv's
// secondary-sid and remembers it; the secondary offset reaches the engine the
// same way.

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
    signal findSubtitlesRequested()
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
            spacing: Theme.compactSectionPadding

            ChipButton {
                id: openButton

                objectName: "inspectorOpenSubtitles"
                width: parent.width - parent.leftPadding - parent.rightPadding
                implicitHeight: Theme.largeChipHeight
                glyph: "plus"
                text: qsTr("Open Subtitles")
                onClicked: subtitleDialog.open()
            }

            ChipButton {
                objectName: "inspectorFindSubtitles"
                width: openButton.width
                implicitHeight: Theme.largeChipHeight
                glyph: "magnifyingglass"
                text: qsTr("Find Subtitles Online…")
                enabled: tab.engine.loaded
                onClicked: tab.findSubtitlesRequested()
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
