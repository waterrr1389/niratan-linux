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

    FormSection {
        title: qsTr("Sources")
        visible: rows.count > 0

        Item {
            width: parent.width
            height: sourceColumn.height

            Column {
                id: sourceColumn
                width: parent.width

                Repeater {
                    id: rows
                    model: page.settings.audioSources

                    Item {
                        id: entry
                        required property var modelData
                        required property int index
                        readonly property string sourceUrl: modelData.url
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
                            }
                        }

                        TapHandler {
                            gesturePolicy: TapHandler.ReleaseWithinBounds
                            enabled: entry.modelData.isCustom
                            acceptedButtons: Qt.RightButton
                            onTapped: menu.popup()
                        }
                        Menu {
                            id: menu
                            objectName: "audioSourceMenu"
                            popupType: Popup.Item

                            MenuItem {
                                objectName: "deleteAudioSourceAction"
                                visible: entry.modelData.isCustom
                                text: qsTr("Delete")
                                onTriggered: page.settings.removeSource(entry.sourceUrl)
                            }
                        }
                    }
                }
            }

            // Keep the grab outside the delegates: each saved move rebuilds
            // the repeater while the pointer is still held.
            MouseArea {
                id: reorder
                property string source
                property string target
                property bool dragging: false
                property point start
                property point pointer
                readonly property real hitSlop: Theme.spacingXs

                anchors.fill: parent
                preventStealing: true
                cursorShape: dragging ? Qt.ClosedHandCursor : Qt.ArrowCursor

                function rowAt(x: real, y: real, expanded: bool): Item {
                    if (!page.flickable.contains(mapToItem(page.flickable, x, y)))
                        return null
                    const inset = expanded ? hitSlop : 0
                    for (let index = 0; index < rows.count; ++index) {
                        const row = rows.itemAt(index)
                        if (!row || (expanded && row.sourceUrl === source))
                            continue
                        if (x >= -inset && x < row.width + inset &&
                                y >= row.y - inset && y < row.y + row.height + inset)
                            return row
                    }
                    return null
                }

                function track() {
                    if (!dragging)
                        return
                    const local = mapFromItem(null, pointer.x, pointer.y)
                    const row = rowAt(local.x, local.y, true)
                    if (!row || row.sourceUrl === target)
                        return
                    target = row.sourceUrl
                    page.settings.moveSource(source, target)
                }

                function follow(x: real, y: real) {
                    pointer = mapToItem(null, x, y)
                    if (!dragging && Math.hypot(pointer.x - start.x, pointer.y - start.y)
                            >= 2 * hitSlop)
                        dragging = true
                    track()
                }

                function finish() {
                    source = ""
                    target = ""
                    dragging = false
                }

                onPressed: mouse => {
                    const row = rowAt(mouse.x, mouse.y, false)
                    const handle = row ? row.reorderHandle : null
                    if (!handle || !handle.contains(mapToItem(handle, mouse.x, mouse.y))) {
                        mouse.accepted = false
                        return
                    }
                    source = row.sourceUrl
                    start = mapToItem(null, mouse.x, mouse.y)
                }
                onPositionChanged: mouse => {
                    if (pressed)
                        follow(mouse.x, mouse.y)
                }
                onReleased: mouse => {
                    follow(mouse.x, mouse.y)
                    finish()
                }
                onCanceled: finish()

                Connections {
                    target: page.flickable
                    enabled: reorder.dragging
                    function onContentYChanged() { reorder.track() }
                }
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
                text: qsTr("Import")
                onClicked: databasePicker.open()
            }
            FormButton {
                objectName: "deleteAudioDatabase"
                visible: page.settings.audioDatabaseSize !== ""
                text: qsTr("Delete android.db (%1)").arg(page.settings.audioDatabaseSize)
                destructive: true
                onClicked: page.settings.deleteAudioDatabase()

                StyledLabel {
                    objectName: "audioDatabaseSize"
                    text: page.settings.audioDatabaseSize
                    visible: false
                }
            }
        }
    }

    FormSection {
        visible: page.settings.error !== ""
        FormRow {
            objectName: "audioSettingsError"
            label: page.settings.error
        }
    }

    property FileDialog databasePicker: FileDialog {
        title: qsTr("Import Local Audio Database")
        fileMode: FileDialog.OpenFile
        nameFilters: [qsTr("Audio databases (*.db)")]
        onAccepted: page.settings.importAudioDatabase(selectedFile)
    }
}
