// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import Niratan

PanelScaffold {
    id: page

    objectName: "settings-anki"
    readonly property list<string> scopes: ["collection", "deck", "deckroot"]
    readonly property AnkiSettingsViewModel model: settings
    readonly property bool hasDecks: settings.availableDecks.length > 0
    // The Queued Cards subpage replaces the form while open.
    property bool queueOpen: false

    AnkiSettingsViewModel {
        id: settings
    }

    Component.onCompleted: settings.open()
    Component.onDestruction: settings.close()

    component ConfigPicker: FormPickerRow {
        constrainMenuHeight: true
    }

    component MappingRow: FormRow {
        id: mappingRow

        required property string field
        required property string mapping
        required property var options
        property bool showMenu: true
        property string noneText: "-"

        signal edited(string text)
        signal optionChosen(string option)

        fillsRow: true

        Column {
            width: mappingRow.width - 2 * Theme.fillRowPaddingHorizontal
            spacing: Theme.spacingXs

            StyledLabel {
                width: parent.width
                text: mappingRow.field
                textStyle: Theme.footnoteFont
                secondary: true
                wrapMode: Text.Wrap
            }

            Row {
                id: inputs

                width: parent.width
                spacing: Theme.spacingXs

                TextField {
                    anchors.verticalCenter: parent.verticalCenter
                    width: inputs.width - (menuButton.visible ? menuButton.width + inputs.spacing : 0)
                    Accessible.name: mappingRow.field
                    placeholderText: qsTr("None")
                    selectByMouse: true
                    text: mappingRow.mapping
                    onTextEdited: mappingRow.edited(text)
                }

                GlyphButton {
                    id: menuButton

                    anchors.verticalCenter: parent.verticalCenter
                    visible: mappingRow.showMenu
                    glyph: "chevron.down"
                    Accessible.name: qsTr("Fields")
                    onClicked: {
                        optionMenu.active = true
                        const menu = optionMenu.item as Menu
                        menu.popup(menuButton)
                    }

                    // Built when first opened: the page has a row per field
                    // and each menu an item per option, over a thousand.
                    Loader {
                        id: optionMenu

                        active: false

                        sourceComponent: Menu {
                            // Some names differ only at their end, so the menu
                            // is as wide as the longest.
                            width: {
                                let widest = implicitWidth
                                for (let i = 0; i < count; ++i)
                                    widest = Math.max(widest, (itemAt(i)?.implicitWidth ?? 0)
                                                      + leftPadding + rightPadding)
                                return Math.min(widest, page.Window.width)
                            }

                            MenuItem {
                                text: mappingRow.noneText
                                onTriggered: mappingRow.optionChosen("")
                            }

                            MenuSeparator {}

                            Repeater {
                                model: mappingRow.options

                                delegate: MenuItem {
                                    required property string modelData

                                    text: modelData
                                    onTriggered: mappingRow.optionChosen(modelData)
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // The connection section and, with queued notes, "Waiting to Send".
    Item {
        id: connectionBlock

        implicitHeight: queueLoader.active ? queueLoader.y + queueLoader.height
                                           : connectionSection.height

        FormSection {
            id: connectionSection

            width: connectionBlock.width
            title: qsTr("AnkiConnect")
            footer: qsTr("Card creation uses AnkiConnect.")

            FormRow {
                id: addressRow
                label: qsTr("Address")

                TextField {
                    id: addressInput

                    Accessible.name: addressRow.label
                    placeholderText: addressRow.label
                    selectByMouse: true
                    text: settings.address
                    onTextEdited: settings.address = text

                    Connections {
                        target: settings

                        function onSettingsChanged() {
                            if (addressInput.text !== settings.address)
                                addressInput.text = settings.address
                        }
                    }
                }
            }

            FormDivider {}
            FormRow {
                id: keyRow
                label: qsTr("API Key (optional)")

                TextField {
                    Accessible.name: keyRow.label
                    placeholderText: keyRow.label
                    selectByMouse: true
                    echoMode: TextInput.Password
                    text: settings.apiKey
                    onTextEdited: settings.apiKey = text
                }
            }

            FormDivider {}
            FormRow {
                id: statusRow

                label: settings.connected ? qsTr("Status: Connected") : qsTr("Status: Not connected")

                Binding {
                    target: statusRow.labelItem
                    property: "secondary"
                    value: true
                }

                FormButton {
                    objectName: "ankiConnect"
                    text: qsTr("Connect")
                    onClicked: settings.connectToAnki()
                }
            }

            FormError {
                x: Theme.rowPadding
                width: parent.width - 2 * x
                bottomPadding: Theme.rowWrappedPadding
                text: settings.connectionError
            }
        }

        // Placed by binding under the connection section, not by the page's
        // column, so it is where it is drawn the moment the first note is
        // queued rather than from the next frame on.
        Loader {
            id: queueLoader

            y: connectionSection.height + page.spacing
            width: connectionBlock.width
            active: settings.queuedCount > 0
            sourceComponent: queueSection
        }
    }

    // Card sections show whenever decks are saved; the Refresh section also
    // shows while connected so a first connect can fetch.
    Loader {
        height: implicitHeight
        active: settings.connected || page.hasDecks
        sourceComponent: connectedSections
    }

    Binding {
        target: page.flickable
        property: "visible"
        value: !page.queueOpen
    }

    Loader {
        parent: page
        anchors.fill: parent
        active: page.queueOpen
        sourceComponent: AnkiQueuePage {
            settings: page.model
            onBackRequested: page.queueOpen = false
        }
    }

    Component {
        id: queueSection

        FormSection {
            FormRow {
                objectName: "ankiQueueRow"
                label: qsTr("Waiting to Send")
                clickable: true
                accessoryItem: queueValue
                onTapped: page.queueOpen = true

                Row {
                    id: queueValue

                    spacing: Theme.spacingXs

                    StyledLabel {
                        readonly property int refused: settings.queuedNotes
                            .filter(note => note.lastError !== "").length

                        anchors.verticalCenter: parent.verticalCenter
                        visible: refused > 0
                        rightPadding: Theme.spacingXs
                        text: qsTr("%1 could not be sent").arg(refused.toLocaleString(Qt.locale(), "f", 0))
                        color: Theme.popupDanger
                    }

                    StyledLabel {
                        anchors.verticalCenter: parent.verticalCenter
                        text: settings.queuedCount.toLocaleString(Qt.locale(), "f", 0)
                        secondary: true
                        monospacedDigits: true
                    }

                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        name: "chevron.right"
                        size: Theme.footnoteFont.pixelSize
                        color: Theme.textTertiary
                    }
                }
            }
        }
    }

    AlertDialog {
        id: fetchAlert

        title: qsTr("Fetch from Anki?")
        message: qsTr("This will refresh decks and models while preserving mappings for fields that still exist.")
        acceptText: qsTr("Fetch")
        rejectText: qsTr("Cancel")
        onAccepted: settings.fetchMetadata()
    }

    AlertDialog {
        id: defaultsAlert

        title: qsTr("Apply defaults?")
        message: qsTr("This replaces mappings for fields defined by the selected note type. Other fields are preserved.")
        acceptText: qsTr("Apply")
        rejectText: qsTr("Cancel")
        onAccepted: settings.applyDefaults()
    }

    AlertDialog {
        title: qsTr("Could Not Update Anki Settings")
        message: settings.errorMessage
        visible: message !== ""
        onClosed: settings.dismissError()
    }

    Component {
        id: connectedSections

        Column {
            spacing: Theme.formSpacing

            FormSection {
                title: qsTr("Refresh")
                footer: qsTr("Fetching refreshes decks and models while preserving mappings for fields that still exist.")

                FormButtonRow {
                    FormButton {
                        objectName: "ankiFetch"
                        text: qsTr("Fetch decks and models from AnkiConnect")
                        busy: settings.busy
                        enabled: !settings.busy
                        // The question is about what a fetch replaces.
                        onClicked: page.hasDecks ? fetchAlert.open() : settings.fetchMetadata()
                    }
                }
            }

            FormSection {
                title: qsTr("AnkiConnect Settings")
                visible: page.hasDecks

                FormSegmentedRow {
                    label: qsTr("Duplicate Scope")
                    model: [qsTr("Collection"), qsTr("Deck"), qsTr("Deck Root")]
                    currentIndex: page.scopes.indexOf(settings.duplicateScope)
                    onActivated: index => settings.duplicateScope = page.scopes[index]
                }

                FormDivider {}
                FormToggleRow {
                    label: qsTr("Check All Models")
                    checked: settings.checkAllModels
                    onToggled: value => settings.checkAllModels = value
                }
            }

            FormSection {
                title: qsTr("Config")
                visible: page.hasDecks

                ConfigPicker {
                    objectName: "ankiDeckPicker"
                    label: qsTr("Deck")
                    model: settings.availableDecks
                    currentIndex: settings.availableDecks.indexOf(settings.selectedDeck)
                    placeholderText: settings.selectedDeck.length > 0 ? settings.selectedDeck : label
                    onActivated: index => settings.selectedDeck = settings.availableDecks[index]
                }

                FormDivider {}
                ConfigPicker {
                    label: qsTr("Model")
                    model: settings.availableNoteTypes
                    currentIndex: settings.availableNoteTypes.indexOf(settings.selectedNoteType)
                    placeholderText: settings.selectedNoteType.length > 0 ? settings.selectedNoteType : label
                    onActivated: index => settings.selectedNoteType = settings.availableNoteTypes[index]
                }
            }

            FormSection {
                title: qsTr("Settings")
                visible: page.hasDecks

                FormToggleRow {
                    label: qsTr("Allow Duplicates")
                    checked: settings.allowDuplicates
                    onToggled: value => settings.allowDuplicates = value
                }

                FormDivider {}
                FormToggleRow {
                    label: qsTr("Compact Glossaries")
                    checked: settings.compactGlossaries
                    onToggled: value => settings.compactGlossaries = value
                }

                FormDivider {}
                FormToggleRow {
                    label: qsTr("Compress Images")
                    checked: settings.compressImages
                    onToggled: value => settings.compressImages = value
                }

                FormDivider {}
                MappingRow {
                    field: qsTr("{popup-selection-text} Fallback")
                    mapping: settings.popupSelectionTextFallback
                    options: settings.popupSelectionTextFallbackOptions
                    noneText: qsTr("None")
                    onEdited: text => settings.popupSelectionTextFallback = text
                    onOptionChosen: option => settings.popupSelectionTextFallback = option
                }
            }

            Loader {
                width: parent.width
                active: page.hasDecks && settings.hasSelectedNoteType
                sourceComponent: fieldsSection
            }
        }
    }

    Component {
        id: fieldsSection

        FormSection {
            title: qsTr("Fields")

            FormButtonRow {
                visible: settings.hasFieldDefaults

                FormButton {
                    text: qsTr("Apply Defaults")
                    onClicked: defaultsAlert.open()
                }
            }

            FormDivider { visible: settings.hasFieldDefaults }

            Repeater {
                model: settings.fields

                delegate: Column {
                    id: fieldSection

                    required property string modelData
                    required property int index

                    width: parent ? parent.width : implicitWidth

                    FormDivider { visible: fieldSection.index > 0 }

                    MappingRow {
                        field: fieldSection.modelData
                        mapping: settings.fieldMappings[fieldSection.modelData] ?? ""
                        options: settings.mappingOptions
                        onEdited: text => settings.setFieldMapping(fieldSection.modelData, text)
                        onOptionChosen: option => settings.setFieldMapping(fieldSection.modelData, option)
                    }
                }
            }

            FormDivider { visible: settings.fields.length > 0 }

            MappingRow {
                field: qsTr("Tags")
                mapping: settings.tags
                options: []
                showMenu: false
                onEdited: text => settings.tags = text
            }
        }
    }
}
