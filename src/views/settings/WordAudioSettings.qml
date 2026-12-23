// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Niratan

PanelScaffold {
    id: page
    objectName: "settings-wordAudio"

    readonly property WordAudioSettingsViewModel settings: WordAudioSettingsViewModel {}
    readonly property list<string> playbackModes: ["interrupt", "duck", "mix"]

    FormError {
        text: page.settings.error
    }

    FormSection {
        title: qsTr("Sources")
        visible: sourceRows.count > 0

        Item {
            width: parent.width
            height: sourceColumn.height

            Column {
                id: sourceColumn
                width: parent.width

                Repeater {
                    id: sourceRows
                    model: page.settings.audioSources

                    Item {
                        id: entry
                        required property var modelData
                        required property int index
                        readonly property string sourceUrl: modelData.url
                        readonly property string reorderKey: sourceUrl
                        readonly property Item reorderHandle: handle
                        objectName: "audioSourceRow"
                        width: sourceColumn.width
                        height: row.height + divider.height

                        FormDivider {
                            id: divider
                            visible: entry.index > 0
                            height: visible ? implicitHeight : 0
                        }

                        FormRow {
                            id: row
                            y: divider.height
                            fillsRow: true

                            RowLayout {
                                width: row.width - Theme.fillRowPaddingHorizontal
                                       - Theme.fillRowPaddingHorizontal
                                spacing: Theme.rowSpacing

                                Item {
                                    id: handle
                                    objectName: "audioSourceReorderHandle"
                                    implicitWidth: Theme.glyphColumnWidth
                                    implicitHeight: Theme.capsuleHeight

                                    Icon {
                                        anchors.centerIn: parent
                                        name: "line.3.horizontal"
                                        size: Theme.glyphSize
                                        color: Theme.textSecondary
                                    }
                                }

                                Column {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    Layout.preferredWidth: 0
                                    spacing: Theme.rowSubtitleSpacing

                                    StyledLabel {
                                        objectName: "audioSourceNameLabel"
                                        width: parent.width
                                        text: entry.modelData.name === "Default"
                                              ? qsTr("Default") : entry.modelData.name
                                        elide: Text.ElideRight
                                    }
                                    StyledLabel {
                                        objectName: "audioSourceUrlLabel"
                                        visible: entry.modelData.isCustom
                                        width: parent.width
                                        text: entry.sourceUrl
                                        textStyle: Theme.captionFont
                                        secondary: true
                                        elide: Text.ElideRight
                                    }
                                }

                                ToggleSwitch {
                                    id: toggle
                                    objectName: "audioSourceEnabledSwitch"
                                    checked: entry.modelData.isEnabled
                                    Accessible.name: entry.modelData.name
                                    onToggled: {
                                        page.settings.setSourceEnabled(entry.sourceUrl, checked)
                                        checked = Qt.binding(() => entry.modelData.isEnabled)
                                    }
                                }

                                GlyphButton {
                                    id: actions
                                    objectName: "audioSourceActions"
                                    glyph: "ellipsis"
                                    filled: false
                                    diameter: Theme.smallGlyphButtonDiameter
                                    Accessible.name: qsTr("Source Actions")
                                    onClicked: menu.popup(actions, 0, actions.height + Theme.spacingXs)
                                }
                            }
                        }

                        TapHandler {
                            gesturePolicy: TapHandler.ReleaseWithinBounds
                            acceptedButtons: Qt.RightButton
                            onTapped: menu.popup()
                        }
                        Menu {
                            id: menu
                            objectName: "audioSourceMenu"
                            popupType: Popup.Item

                            MenuItem {
                                text: qsTr("Move Up")
                                enabled: entry.index > 0
                                onTriggered: page.settings.moveSource(entry.sourceUrl,
                                    page.settings.audioSources[entry.index - 1].url)
                            }
                            MenuItem {
                                text: qsTr("Move Down")
                                enabled: entry.index + 1 < sourceRows.count
                                onTriggered: page.settings.moveSource(entry.sourceUrl,
                                    page.settings.audioSources[entry.index + 1].url)
                            }
                            MenuItem {
                                objectName: "deleteAudioSourceAction"
                                visible: entry.modelData.isCustom
                                height: entry.modelData.isCustom ? implicitHeight : 0
                                text: qsTr("Delete")
                                onTriggered: page.settings.removeSource(entry.sourceUrl)
                            }
                        }
                    }
                }
            }

            ReorderArea {
                rows: sourceRows
                flickable: page.flickable
                onMoved: (source, target) => page.settings.moveSource(source, target)
            }
        }
    }

    FormSection {
        title: qsTr("Add Source")
        footer: qsTr("Yomitan JSON audio sources are supported")

        FormRow {
            id: nameRow
            label: qsTr("Name")
            TextField {
                id: nameField
                objectName: "audioSourceName"
                width: Math.max(0, Math.min(implicitWidth, nameRow.width - nameRow.labelX
                               - nameRow.labelItem.implicitWidth - nameRow.minimumGap
                               - nameRow.spacing - nameRow.padding))
                Accessible.name: nameRow.label
                placeholderText: qsTr("Name")
            }
        }
        FormDivider {}
        FormRow {
            id: urlRow
            label: qsTr("URL")
            TextField {
                id: urlField
                objectName: "audioSourceUrl"
                width: Math.max(0, nameField.width - addButton.width - urlRow.spacing)
                Accessible.name: urlRow.label
                placeholderText: qsTr("URL")
                inputMethodHints: Qt.ImhUrlCharactersOnly
            }
            FormButton {
                id: addButton
                objectName: "addAudioSource"
                glyph: "plus"
                Accessible.name: qsTr("Add Source")
                enabled: nameField.text.trim() !== "" && urlField.text.trim() !== ""
                onClicked: {
                    if (page.settings.addSource(nameField.text, urlField.text)) {
                        nameField.clear()
                        urlField.clear()
                    }
                }
            }
        }
    }

    FormSection {
        title: qsTr("Playback")

        FormToggleRow {
            label: qsTr("Auto-play on Lookup")
            controlName: "audioAutoplaySwitch"
            checked: page.settings.audioAutoplay
            onToggled: checked => page.settings.setAudioAutoplay(checked)
        }
        FormDivider {}
        FormSegmentedRow {
            objectName: "audioPlaybackModePicker"
            label: qsTr("Background Audio")
            model: [qsTr("Interrupt"), qsTr("Lower Volume"), qsTr("Keep Volume")]
            currentIndex: page.playbackModes.indexOf(page.settings.audioPlaybackMode)
            onActivated: index => page.settings.setAudioPlaybackMode(page.playbackModes[index])
        }
    }

    FormSection {
        title: qsTr("Preferred Recording")
        footer: qsTr("Choosing a recording from a word's audio menu makes that kind of recording the default for this profile whenever a word has one.")

        FormRow {
            objectName: "preferredRecordingRow"
            label: page.settings.preferredRecording !== ""
                   ? page.settings.preferredRecording : qsTr("None")
            FormButton {
                objectName: "forgetPreferredRecording"
                visible: page.settings.preferredRecording !== ""
                text: qsTr("Forget")
                onClicked: page.settings.forgetPreferredRecording()
            }
        }
    }

    FormSection {
        title: qsTr("Local Audio")
        footer: qsTr("Import a local audio database for offline dictionary audio. The local audio source is automatically added when enabled.")

        FormToggleRow {
            label: qsTr("Enable")
            controlName: "enableLocalAudioSwitch"
            checked: page.settings.enableLocalAudio
            onToggled: checked => page.settings.setEnableLocalAudio(checked)
        }
        FormDivider { visible: page.settings.enableLocalAudio }
        FormButtonRow {
            visible: page.settings.enableLocalAudio
            FormButton {
                objectName: "importAudioDatabase"
                enabled: !page.settings.importingAudioDatabase
                text: qsTr("Import")
                onClicked: databasePicker.open()
            }
            FormButton {
                objectName: "deleteAudioDatabase"
                visible: page.settings.audioDatabaseSize !== ""
                enabled: !page.settings.importingAudioDatabase
                text: qsTr("Delete android.db (%1)").arg(page.settings.audioDatabaseSize)
                destructive: true
                onClicked: deleteDatabaseAlert.open()

                StyledLabel {
                    objectName: "audioDatabaseSize"
                    text: page.settings.audioDatabaseSize
                    visible: false
                }
            }
        }
        FormDivider { visible: importRow.visible }
        FormRow {
            id: importRow

            objectName: "audioDatabaseImportRow"
            visible: page.settings.importingAudioDatabase
            label: qsTr("Importing…")

            ProgressTrack {
                anchors.verticalCenter: parent.verticalCenter
                width: Theme.progressBarWidth
                value: page.settings.audioDatabaseImportPercent / 100
            }
            FormButton {
                sizeToLabel: true
                text: qsTr("Cancel")
                onClicked: page.settings.cancelAudioDatabaseImport()
            }
        }
        FormDivider { visible: importErrorRow.visible }
        FormRow {
            id: importErrorRow

            objectName: "audioDatabaseErrorRow"
            visible: page.settings.audioDatabaseError !== ""
            label: page.settings.audioDatabaseError
            glyph: "exclamationmark.triangle"
            glyphColor: Theme.popupDanger
        }
    }

    AlertDialog {
        id: deleteDatabaseAlert

        objectName: "audioDatabaseDeleteAlert"
        title: qsTr("Delete Audio Database")
        message: qsTr("Delete \"%1\"? This cannot be undone.").arg("android.db")
        acceptText: qsTr("Delete")
        acceptDestructive: true
        rejectText: qsTr("Cancel")
        onAccepted: page.settings.deleteAudioDatabase()
    }

    property FileDialog databasePicker: FileDialog {
        title: qsTr("Import Local Audio Database")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("Audio databases (*.db)")]
        onAccepted: page.settings.importAudioDatabase(selectedFile)
    }
}
