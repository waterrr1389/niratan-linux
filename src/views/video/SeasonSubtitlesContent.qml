// SPDX-License-Identifier: GPL-3.0-or-later
//
// The subtitles of a season (SubtitleSeasonViewModel): which file each video is
// to get, then what became of it.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import Niratan

Item {
    id: view

    // A SubtitleSeasonViewModel, or a stand-in with its properties.
    required property var season

    readonly property bool planning: view.season.state === "files"
    readonly property bool running: view.season.state === "running"
    readonly property bool finished: view.season.state === "finished"

    signal settingsRequested()
    signal closeRequested()

    function reset(): void {
        titleStates.reset()
    }

    SubtitleSitePicker {
        id: sitePicker

        width: parent.width
        visible: !view.running && !view.finished
        search: view.season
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
        search: view.season
        onSettingsRequested: view.settingsRequested()
        onCloseRequested: view.closeRequested()
    }

    FadingScaffold {
        id: list

        parent: body
        objectName: "seasonSubtitles"
        shown: view.planning || view.running || view.finished

        FormSection {
            title: view.season.title

            headerAccessory: LinkButton {
                objectName: "seasonChangeTitle"
                visible: view.planning
                small: true
                text: qsTr("Change")
                onClicked: view.season.search(view.season.query)
            }
            footer: view.running
                ? qsTr("Closing this window stops the download. What is saved by then stays.")
                : view.planning
                ? qsTr("Subtitles are saved next to the videos. No file is replaced. See this title on <a href=\"%1\">%2</a>.").arg(view.season.pageUrl).arg(view.season.siteName)
                : ""

            FormPickerRow {
                visible: view.planning && view.season.seasons.length > 1
                controlName: "seasonPicker"
                label: qsTr("Videos")
                largeList: true
                model: view.season.seasons
                currentIndex: view.season.seasonIndex
                onActivated: index => view.season.chooseSeason(index)
            }

            FormDivider { visible: view.planning && view.season.seasons.length > 1 }
            FormPickerRow {
                visible: view.planning && view.season.releases.length > 1
                controlName: "seasonRelease"
                label: qsTr("Release")
                subtitle: qsTr("One release for all episodes where possible. Gaps are filled from others.")
                largeList: true
                model: view.season.releases
                currentIndex: view.season.releaseIndex
                onActivated: index => view.season.chooseRelease(index)
            }

            FormDivider { visible: view.planning && view.season.releases.length > 1 }
            FormRow {
                objectName: "seasonActivity"
                visible: view.season.activity.length > 0
                label: view.season.activity

                BusyIndicator {
                    anchors.verticalCenter: parent.verticalCenter
                }
            }

            FormRow {
                objectName: "seasonNotice"
                visible: !view.running && view.season.notice.length > 0
                label: view.season.notice
                glyph: "exclamationmark.triangle"
                glyphColor: Theme.popupDanger
            }

            FormRow {
                visible: view.running
                label: qsTr("%1 of %2").arg(view.season.doneCount).arg(view.season.runCount)

                ProgressTrack {
                    objectName: "seasonProgress"
                    anchors.verticalCenter: parent.verticalCenter
                    width: Theme.dialogWidth / 2
                    value: view.season.runCount > 0
                           ? view.season.doneCount / view.season.runCount : 0
                    Accessible.name: qsTr("Progress")
                }
            }

            FormDivider { visible: view.finished && view.season.notice.length > 0 }
            FormRow {
                objectName: "seasonSummary"
                visible: view.finished
                label: view.season.summary
                glyph: view.season.failedCount > 0 || view.season.stopped ? "exclamationmark.triangle" : "checkmark.circle"
                glyphColor: view.season.failedCount > 0 || view.season.stopped ? Theme.popupDanger : Theme.accent
            }

            FormButtonRow {
                FormButton {
                    objectName: "seasonDownload"
                    visible: view.planning
                    prominent: true
                    enabled: view.season.tickedCount > 0
                    text: view.season.tickedCount === 1 ? qsTr("Download 1 Subtitle")
                        : qsTr("Download %1 Subtitles").arg(view.season.tickedCount)
                    onClicked: view.season.download()
                }

                FormButton {
                    objectName: "seasonTickAll"
                    visible: view.planning
                    text: view.season.tickedCount > 0 ? qsTr("Select None") : qsTr("Select All")
                    onClicked: view.season.tickAll(view.season.tickedCount === 0)
                }

                FormButton {
                    objectName: "seasonCancel"
                    visible: view.running
                    text: qsTr("Cancel")
                    onClicked: view.season.cancel()
                }

                FormButton {
                    objectName: "seasonDone"
                    visible: view.finished
                    prominent: true
                    text: qsTr("Done")
                    onClicked: view.closeRequested()
                }

                FormButton {
                    objectName: "seasonRetry"
                    visible: view.finished && (view.season.failedCount > 0 || view.season.stopped)
                    text: view.season.stopped ? qsTr("Continue") : qsTr("Try Failed Again")
                    onClicked: view.season.continueDownload()
                }

                FormButton {
                    objectName: "seasonPlanAgain"
                    visible: view.finished
                    text: qsTr("Back to the List")
                    onClicked: view.season.planAgain()
                }
            }
        }

        FormSection {
            title: qsTr("Episodes")

            Repeater {
                model: view.season.rows

                delegate: Column {
                    id: episode

                    required property int index
                    required property string video
                    required property string file
                    required property string detail
                    required property bool ticked
                    required property string progress

                    width: parent?.width ?? 0

                    FormDivider { visible: episode.index > 0 }
                    FormRow {
                        objectName: "seasonRow"
                        label: episode.video
                        subtitle: [episode.file, episode.detail].filter(part => part.length > 0).join("\n")

                        CheckBox {
                            objectName: "seasonTick"
                            visible: episode.progress.length === 0 && episode.file.length > 0
                            enabled: view.planning
                            checked: episode.ticked
                            Accessible.name: episode.video
                            Accessible.description: episode.file
                            // The box stays bound to what the plan says.
                            onToggled: {
                                view.season.setTicked(episode.index, checked)
                                checked = Qt.binding(() => episode.ticked)
                            }
                        }

                        BusyIndicator {
                            anchors.verticalCenter: parent.verticalCenter
                            visible: episode.progress === "running"
                            running: visible
                        }

                        Icon {
                            anchors.verticalCenter: parent.verticalCenter
                            visible: episode.progress === "saved" || episode.progress === "failed"
                            name: episode.progress === "saved" ? "checkmark.circle"
                                                               : "exclamationmark.triangle"
                            size: Theme.glyphSize
                            color: episode.progress === "saved" ? Theme.accent : Theme.popupDanger
                        }
                    }
                }
            }
        }
    }
}
