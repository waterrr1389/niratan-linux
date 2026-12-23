// SPDX-License-Identifier: GPL-3.0-or-later
//
// The states of a subtitle search online (SubtitleSearchViewModel): choosing
// the title, then one of its files.

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

Item {
    id: found

    // A SubtitleSearchViewModel, or a stand-in with its properties.
    required property var search

    signal settingsRequested()
    signal closeRequested()

    function reset(): void {
        titleStates.reset()
    }

    SubtitleSitePicker {
        id: sitePicker

        width: parent.width
        search: found.search
    }

    Item {
        id: body

        anchors.fill: parent
        anchors.topMargin: sitePicker.height
    }

    SubtitleTitleStates {
        id: titleStates

        parent: body
        anchors.fill: parent
        search: found.search
        onSettingsRequested: found.settingsRequested()
        onCloseRequested: found.closeRequested()
    }

    FadingScaffold {
        parent: body
        objectName: "subtitleSearchFiles"
        shown: found.search.state === "files"

        FormSection {
            title: found.search.title

            headerAccessory: LinkButton {
                objectName: "subtitleSearchChange"
                small: true
                text: qsTr("Change")
                onClicked: found.search.search(found.search.query)
            }

            FormStepperRow {
                objectName: "subtitleSearchSeason"
                visible: found.search.hasSeasons
                label: qsTr("Season")
                value: found.search.season
                from: 0
                to: 99
                valueText: found.search.season === 0 ? qsTr("Specials") : found.search.season
                editable: true
                onStepped: value => found.search.setSeason(value)
            }

            FormDivider { visible: found.search.hasSeasons }
            FormStepperRow {
                objectName: "subtitleSearchEpisode"
                visible: !found.search.movie
                label: qsTr("Episode")
                value: found.search.episode
                from: -1
                to: 9999
                valueText: found.search.episode < 0 ? qsTr("Any") : found.search.episode
                editable: true
                onStepped: value => found.search.setEpisode(value)
            }

            FormDivider { visible: !found.search.movie }
            FormToggleRow {
                controlName: "subtitleSearchShowAll"
                label: qsTr("Show All Files")
                checked: found.search.showAll
                onToggled: value => found.search.setShowAll(value)
            }
        }

        FormSection {
            title: found.search.pack.length > 0 ? found.search.pack : qsTr("Files")
            footer: qsTr("See this title on <a href=\"%1\">%2</a>. Files that cannot be opened here can be downloaded there.")
                .arg(found.search.pageUrl).arg(found.search.siteName)

            headerAccessory: LinkButton {
                objectName: "subtitleSearchLeavePack"
                visible: found.search.pack.length > 0
                small: true
                text: qsTr("Back")
                onClicked: found.search.leavePack()
            }

            FormRow {
                objectName: "subtitleSearchError"
                visible: found.search.downloadError.length > 0
                label: found.search.downloadError
                glyph: "exclamationmark.triangle"
                glyphColor: Theme.popupDanger
            }

            FormDivider {
                visible: found.search.notice.length > 0 && found.search.downloadError.length > 0
            }
            FormRow {
                objectName: "subtitleSearchNotice"
                visible: found.search.notice.length > 0
                label: found.search.notice
            }

            Repeater {
                model: found.search.files

                delegate: Column {
                    id: file

                    required property int index
                    required property var modelData

                    width: parent.width

                    FormDivider {
                        visible: file.index > 0 || found.search.notice.length > 0
                                 || found.search.downloadError.length > 0
                    }
                    FormRow {
                        objectName: "subtitleSearchFile"
                        label: file.modelData.name
                        subtitle: file.modelData.detail

                        FormButton {
                            objectName: "subtitleSearchDownload"
                            visible: file.modelData.kind !== "closedPack"
                            text: file.modelData.kind === "pack" ? qsTr("Open") : qsTr("Download")
                            prominent: file.modelData.suggested
                            busy: found.search.downloadingRow === file.index
                            enabled: found.search.downloadingRow < 0
                            Accessible.description: file.modelData.name
                            onClicked: found.search.download(file.index)
                        }
                    }
                }
            }
        }
    }
}
