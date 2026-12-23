// SPDX-License-Identifier: GPL-3.0-or-later
//
// The states of a subtitle search on Jimaku (JimakuSearchViewModel): choosing
// the title, then one of its files.

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

Item {
    id: found

    // A JimakuSearchViewModel, or a stand-in with its properties.
    required property var search

    signal settingsRequested()
    signal closeRequested()

    function reset(): void {
        chooser.resetField()
    }

    Connections {
        target: found.search

        // Nothing but typing a title leads on from here.
        function onChanged() {
            if (found.search.state === "choosing" && found.search.candidates.length === 0)
                chooser.focusField()
        }
    }

    ListStatus {
        visible: found.search.state === "loading"
        busy: true
    }

    SheetMessage {
        visible: found.search.state === "needsKey" || found.search.state === "failed"
                 || found.search.state === "saved"
        messageName: "subtitleSearchMessage"
        text: found.search.message.length > 0 ? found.search.message
            : qsTr("Connect your free Jimaku account in Settings to find Japanese subtitles.")

        FormButton {
            objectName: "subtitleSearchChangeTitle"
            visible: found.search.state === "failed"
            text: found.search.canCancel ? qsTr("Cancel") : qsTr("Change Title")
            onClicked: found.search.canCancel ? found.search.cancelSearch()
                                                : found.search.search(found.search.query)
        }

        FormButton {
            objectName: "subtitleSearchAction"
            prominent: true
            text: found.search.state === "needsKey" ? qsTr("Open Settings")
                : found.search.state === "saved" ? qsTr("Done") : qsTr("Try Again")
            onClicked: {
                if (found.search.state === "needsKey")
                    found.settingsRequested()
                else if (found.search.state === "saved")
                    found.closeRequested()
                else
                    found.search.retry()
            }
        }
    }

    TitleChooser {
        id: chooser

        objectName: "subtitleSearchChooser"
        namePrefix: "subtitleSearch"
        shown: found.search.state === "choosing"
        query: found.search.query
        candidates: found.search.candidates
        canCancel: found.search.canCancel
        placeholderText: qsTr("Title on Jimaku")
        emptyText: found.search.query.length > 0
            ? qsTr("Jimaku has nothing by this title. Try its Japanese title or a shorter one.")
            : qsTr("The file's name does not say what this is. Search for its title.")
        onSearched: text => found.search.search(text)
        onCanceled: found.search.cancelSearch()
        onChosen: index => found.search.chooseEntry(index)
    }

    FadingScaffold {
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
            footer: qsTr("See this title on <a href=\"%1\">Jimaku</a>. Files that cannot be opened here can be downloaded there.")
                .arg(found.search.pageUrl)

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
