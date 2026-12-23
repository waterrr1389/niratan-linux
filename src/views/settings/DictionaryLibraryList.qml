// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import Niratan

Item {
    id: list

    required property DictionarySettingsViewModel libraryModel
    // The page's scroll area, which clips the rows a drag may target.
    required property Flickable flickable
    required property list<string> categories

    height: rowsColumn.height

    Column {
        id: rowsColumn

        width: parent.width

        Repeater {
            id: rowsRepeater

            model: list.libraryModel.rows

            delegate: dictionaryRow
        }
    }

    ReorderArea {
        rows: rowsRepeater
        flickable: list.flickable
        onMoved: (source, target) => list.libraryModel.move(source, target)
    }

    AlertDialog {
        id: deleteAlert

        property string dictionaryTitle

        objectName: "dictionaryDeleteAlert"
        title: qsTr("Delete Dictionary")
        message: qsTr("Delete \"%1\"? This cannot be undone.").arg(deleteAlert.dictionaryTitle)
        acceptText: qsTr("Delete")
        acceptDestructive: true
        rejectText: qsTr("Cancel")
        onAccepted: list.libraryModel.remove(deleteAlert.dictionaryTitle)
    }

    Component {
        id: dictionaryRow

        Item {
            id: entry

            required property var modelData
            required property int index
            readonly property string reorderKey: modelData.title
            readonly property Item reorderHandle: handleArea

            width: rowsColumn.width
            height: entryColumn.height

            Column {
                id: entryColumn

                width: parent.width

                FormDivider { visible: entry.index > 0 }

                FormRow {
                    id: entryRow

                    label: entry.modelData.title
                    glyph: "line.3.horizontal"
                    glyphColor: Theme.textTertiary

                    MenuPicker {
                        visible: list.libraryModel.dictionaryType === "Term"
                        Accessible.name: qsTr("Category")
                        model: [qsTr("No Category"), qsTr("Monolingual"), qsTr("Bilingual"), qsTr("Exclude")]
                        currentIndex: list.categories.indexOf(entry.modelData.category)
                        onActivated: index => list.libraryModel.setCategory(entry.modelData.title, list.categories[index])
                    }

                    ToggleSwitch {
                        objectName: "dictionaryEnabledSwitch"
                        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                        Accessible.name: entry.modelData.title
                        checked: entry.modelData.enabled
                        onToggled: list.libraryModel.setEnabled(entry.modelData.title, checked)
                    }

                    GlyphButton {
                        id: actions

                        glyph: "ellipsis"
                        filled: false
                        diameter: Theme.smallGlyphButtonDiameter
                        Accessible.name: qsTr("Dictionary Actions")
                        onClicked: {
                            actionsMenu.active = true
                            const menu = actionsMenu.item as Menu
                            menu.popup(actions)
                        }

                        // Built when first opened: every move of a reorder
                        // drag rebuilds the rows.
                        Loader {
                            id: actionsMenu

                            active: false

                            sourceComponent: Menu {
                                MenuItem {
                                    text: qsTr("Move Up")
                                    enabled: entry.index > 0
                                    onTriggered: list.libraryModel.move(entry.modelData.title, list.libraryModel.rows[entry.index - 1].title)
                                }

                                MenuItem {
                                    text: qsTr("Move Down")
                                    enabled: entry.index + 1 < list.libraryModel.rows.length
                                    onTriggered: list.libraryModel.move(entry.modelData.title, list.libraryModel.rows[entry.index + 1].title)
                                }

                                MenuSeparator {}

                                MenuItem {
                                    text: qsTr("Delete")
                                    onTriggered: {
                                        deleteAlert.dictionaryTitle = entry.modelData.title
                                        deleteAlert.open()
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Item {
                id: handleArea

                objectName: "dictionaryReorderHandle"
                x: entryRow.padding
                y: entryRow.y
                width: Theme.glyphColumnWidth
                height: entryRow.height

                HoverHandler {
                    cursorShape: Qt.OpenHandCursor
                }
            }
        }
    }
}
