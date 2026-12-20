// SPDX-License-Identifier: GPL-3.0-or-later
// Features/Settings/DictionaryView.swift: body, DictionaryBehaviorSettingsSections,
// dictionaryTypePicker, DictionaryCategoryPicker and CollapsedDictionariesSheet.
// Rows reorder by dragging their handle (dictionaryReorderGesture), and the row
// menu keeps Move Up and Move Down for the keyboard. The library does not
// expose revision captions.
//
// The Lookup card follows DictionaryBehaviorSettingsSections in order:
// Frequency Sorting writes one of LookupFrequencySortOrder's raw strings, and
// while the order is not Auto a Frequency Dictionary picker and the ranking
// footer appear. The picker lists None first when the stored name is not an
// enabled title, carrying the stored name so choosing it changes nothing, then
// the enabled titles in resolved order. The Search Text card's Text Size row
// writes the resolved searchTextSize.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Niratan

PanelScaffold {
    id: page

    objectName: "settings-dictionaries"
    readonly property list<string> types: ["Term", "Frequency", "Pitch", "Kanji"]
    readonly property list<string> categories: ["none", "monolingual", "bilingual", "exclude"]
    readonly property list<string> collapseModes: ["Expand All", "Collapse All", "Custom"]
    readonly property list<string> frequencySortOrders: ["Auto", "Ascending", "Descending"]
    readonly property var frequencySortLabels: [qsTr("Auto"), qsTr("Ascending"), qsTr("Descending")]
    readonly property bool frequencyDictionaryUnknown:
        library.frequencyDictionaryTitles.indexOf(preferences.frequencySortDictionary) < 0
    readonly property var frequencyDictionaryValues:
        (frequencyDictionaryUnknown ? [preferences.frequencySortDictionary] : [])
            .concat(library.frequencyDictionaryTitles)
    readonly property var frequencyDictionaryLabels:
        (frequencyDictionaryUnknown ? [qsTr("None")] : []).concat(library.frequencyDictionaryTitles)
    readonly property bool dictionaryBusy: library.isImporting || library.isUpdating ||
                                           library.isCheckingUpdates

    SettingsViewModel {
        id: preferences
    }

    DictionarySettingsViewModel {
        id: library
        Component.onCompleted: library.openAsync()
        onUpdateCheckFinished: {
            if (library.updateCandidates.length === 0) {
                if (library.error === "")
                    noUpdatesAlert.open()
            } else if (library.error === "") {
                updatesDialog.open()
            } else {
                page.offerUpdatesAfterError = true
            }
        }
        onErrorChanged: {
            if (library.error !== "")
                errorAlert.open()
        }
    }

    FileDialog {
        id: importDialog

        title: qsTr("Import Dictionaries")
        fileMode: FileDialog.OpenFiles
        nameFilters: [qsTr("Yomitan dictionaries (*.zip)")]
        onAccepted: library.importFiles(selectedFiles)
    }

    Dialog {
        id: cssDialog

        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(Theme.wideDialogWidth, parent ? parent.width : Theme.wideDialogWidth)
        modal: true
        title: qsTr("Custom CSS")
        onAboutToShow: cssInput.text = preferences.customCSS
        onClosed: preferences.customCSS = cssInput.text

        contentItem: ScrollView {
            implicitHeight: Theme.dialogEditorHeight
            contentWidth: availableWidth
            clip: true

            TextArea {
                id: cssInput

                Accessible.name: cssDialog.title
                font.family: "monospace"
                textFormat: TextEdit.PlainText
                wrapMode: TextEdit.Wrap
            }
        }

        footer: DialogButtonBox {
            Button {
                text: qsTr("Reset")
                DialogButtonBox.buttonRole: DialogButtonBox.ResetRole
                onClicked: cssInput.clear()
            }

            Button {
                text: qsTr("Close")
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
                onClicked: cssDialog.close()
            }
        }
    }

    DictionarySelectionDialog {
        id: recommendedDialog
        objectName: "recommendedDictionariesDialog"
        title: qsTr("Download Dictionaries")
        entries: library.recommended
        actionText: qsTr("Download")
        onConfirmed: selected => library.downloadRecommendations(selected.map(entry => entry.id))
    }

    DictionarySelectionDialog {
        id: updatesDialog
        objectName: "dictionaryUpdatesDialog"
        title: qsTr("Update Dictionaries")
        entries: library.updateCandidates
        updates: true
        actionText: qsTr("Update")
        onConfirmed: selected => library.updateDictionaries(selected)
    }

    Dialog {
        id: noUpdatesAlert
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        objectName: "noDictionaryUpdatesAlert"
        title: qsTr("No Dictionary Updates")
        standardButtons: Dialog.Ok
        exit: null
        Label { text: qsTr("All dictionaries are already up to date.") }
    }

    Dialog {
        id: errorAlert
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(Theme.dialogWidth, parent ? parent.width : Theme.dialogWidth)
        modal: true
        objectName: "dictionaryErrorAlert"
        title: qsTr("Dictionary Error")
        standardButtons: Dialog.Ok
        onClosed: {
            if (library.updateCandidates.length > 0 && library.error !== "" &&
                    page.offerUpdatesAfterError) {
                page.offerUpdatesAfterError = false
                updatesDialog.open()
            }
        }
        Label {
            width: errorAlert.availableWidth
            text: library.error
            wrapMode: Text.Wrap
        }
    }
    property bool offerUpdatesAfterError: false

    Dialog {
        id: collapsedDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(Theme.dialogWidth, parent ? parent.width : Theme.dialogWidth)
        modal: true
        objectName: "collapsedDictionariesDialog"
        title: qsTr("Collapse Dictionaries")
        standardButtons: Dialog.Close
        enter: null
        contentItem: ListView {
            id: collapseList
            clip: true
            implicitHeight: Math.min(Theme.dialogEditorHeight,
                                     (headerItem ? headerItem.height : 0) + count * Theme.rowMinHeight)
            model: library.termDictionaryTitles
            ScrollBar.vertical: ScrollBar {}

            header: Column {
                id: collapseHeader
                width: collapseList.width
                spacing: Theme.spacingSm

                StyledLabel {
                    visible: library.termDictionaryTitles.length === 0
                    text: qsTr("No Term Dictionaries")
                    weight: Theme.weightSemibold
                }
                StyledLabel {
                    width: collapseHeader.width
                    text: library.termDictionaryTitles.length === 0
                          ? qsTr("Install a term dictionary before customizing collapsed dictionaries.")
                          : qsTr("Choose which term dictionaries start collapsed in lookup results.")
                    secondary: true
                    wrapMode: Text.Wrap
                }
                StyledLabel {
                    visible: library.termDictionaryTitles.length > 0
                    text: qsTr("Dictionaries")
                    textStyle: Theme.subheadlineFont
                    secondary: true
                }
            }
            delegate: FormRow {
                id: collapsedRow
                required property string modelData
                width: collapseList.width
                objectName: "collapsedDictionaryRow"
                readonly property string dictionaryTitle: modelData
                readonly property bool collapsed:
                    library.collapsedTitles.indexOf(dictionaryTitle) >= 0
                label: dictionaryTitle
                glyph: collapsed ? "chevron.right" : "chevron.down"
                clickable: true
                onTapped: library.toggleCollapsed(collapsedRow.dictionaryTitle)
            }
        }
    }

    StyledLabel {
        visible: preferences.error.length > 0
        text: preferences.error
        color: Theme.popupDanger
        wrapMode: Text.Wrap
    }
    StyledLabel {
        objectName: "dictionaryBusyStatus"
        visible: page.dictionaryBusy
        text: library.currentImport
    }

    FormSection {
        title: qsTr("Dictionaries")

        FormButtonRow {
            FormButton {
                objectName: "recommendedDictionariesButton"
                text: qsTr("Recommended Dictionaries")
                enabled: !page.dictionaryBusy && library.recommended.length > 0
                onClicked: recommendedDialog.open()
            }

            FormButton {
                text: qsTr("Import")
                glyph: "plus"
                enabled: !page.dictionaryBusy
                onClicked: importDialog.open()
            }

            FormButton {
                objectName: "dictionaryCssButton"
                text: qsTr("Custom CSS")
                glyph: "curlybraces"
                onClicked: cssDialog.open()
            }
        }

        FormDivider {}
        FormRow {
            label: qsTr("Supported Formats")
            subtitle: qsTr("Yomitan term, frequency, pitch and kanji dictionaries (.zip) are supported")
        }
    }

    FormSection {
        objectName: "dictionaryUpdatesCard"
        title: qsTr("Updates")
        visible: library.hasUpdatableDictionaries
        FormRow {
            label: qsTr("Last Update")
            StyledLabel { objectName: "lastDictionaryUpdate"; text: library.lastUpdate }
        }
        FormDivider {}
        FormButtonRow {
            FormButton {
                objectName: "checkDictionaryUpdates"
                text: qsTr("Update Dictionaries")
                enabled: library.hasUpdatableDictionaries && !page.dictionaryBusy
                onClicked: library.checkForUpdates()
            }
        }
    }

    FormSection {
        title: qsTr("Settings")

        FormToggleRow {
            label: qsTr("Default to Dictionary Tab")
            checked: preferences.dictionaryTabDefault
            onToggled: value => preferences.dictionaryTabDefault = value
        }
    }

    FormSection {
        title: qsTr("Lookup")
        footer: preferences.frequencySortOrder !== "Auto"
                ? qsTr("Results with the same match are ranked by the selected frequency dictionary. Results without a value are listed last.") : ""

        FormToggleRow {
            label: qsTr("Scan Non-Japanese Text")
            checked: preferences.scanNonJapaneseText
            onToggled: value => preferences.scanNonJapaneseText = value
        }

        FormDivider {}
        FormStepperRow {
            label: qsTr("Max Results")
            editable: true
            from: 1
            to: 50
            value: preferences.maxResults
            valueText: String(value)
            onStepped: value => preferences.maxResults = value
        }

        FormDivider {}
        FormStepperRow {
            label: qsTr("Scan Length")
            editable: true
            from: 1
            to: 64
            value: preferences.scanLength
            valueText: String(value)
            onStepped: value => preferences.scanLength = value
        }

        FormDivider {}
        FormPickerRow {
            controlName: "frequencySortPicker"
            label: qsTr("Frequency Sorting")
            model: page.frequencySortLabels
            currentIndex: Math.max(0, page.frequencySortOrders.indexOf(preferences.frequencySortOrder))
            onActivated: index => preferences.frequencySortOrder = page.frequencySortOrders[index]
        }

        Loader {
            width: parent ? parent.width : 0
            active: preferences.frequencySortOrder !== "Auto"

            sourceComponent: Column {
                FormDivider {}
                FormPickerRow {
                    controlName: "frequencyDictionaryPicker"
                    label: qsTr("Frequency Dictionary")
                    model: page.frequencyDictionaryLabels
                    currentIndex: Math.max(0, page.frequencyDictionaryValues.indexOf(preferences.frequencySortDictionary))
                    onActivated: index => preferences.frequencySortDictionary = page.frequencyDictionaryValues[index]
                }
            }
        }
    }

    FormSection {
        title: qsTr("Search Text")

        FormStepperRow {
            objectName: "searchTextSizeRow"
            label: qsTr("Text Size")
            editable: true
            from: 12
            to: 48
            value: preferences.searchTextSize
            valueText: String(value)
            onStepped: value => preferences.searchTextSize = value
        }
    }

    FormSection {
        title: qsTr("Collapse Dictionaries")

        FormSegmentedRow {
            objectName: "dictionaryCollapseModePicker"
            label: qsTr("Mode")
            model: [qsTr("Expand All"), qsTr("Collapse All"), qsTr("Custom")]
            currentIndex: page.collapseModes.indexOf(preferences.collapseMode)
            onActivated: index => preferences.collapseMode = page.collapseModes[index]
        }
        FormToggleRow {
            label: qsTr("Expand First Dictionary")
            controlName: "expandFirstDictionarySwitch"
            visible: preferences.collapseMode !== "Expand All"
            checked: preferences.expandFirstDictionary
            onToggled: value => preferences.expandFirstDictionary = value
        }
        FormButtonRow {
            visible: preferences.collapseMode === "Custom"
            FormButton {
                objectName: "configureCollapsedDictionaries"
                text: qsTr("Configure")
                onClicked: collapsedDialog.open()
            }
        }
    }

    FormSection {
        title: qsTr("Behaviour")
        footer: qsTr("Two-column layout is recommended only on larger screens or when using full-width.")

        FormToggleRow {
            label: qsTr("Two-Column Layout")
            checked: preferences.twoColumnLayout
            onToggled: value => preferences.twoColumnLayout = value
        }

        FormDivider {}
        FormToggleRow {
            label: qsTr("Compact Glossaries")
            checked: preferences.compactGlossaries
            onToggled: value => preferences.compactGlossaries = value
        }
        FormToggleRow {
            label: qsTr("Deduplicate Pitch Accents")
            controlName: "pitchDedupeSwitch"
            checked: preferences.deduplicatePitchAccents
            onToggled: value => preferences.deduplicatePitchAccents = value
        }
    }

    FormSection {
        title: qsTr("Dictionaries")
        footer: library.dictionaryType === "Term" && library.rows.length > 0
                ? qsTr("Category for Anki definition fields") : ""
        headerAccessory: SegmentedPicker {
            Accessible.name: qsTr("Dictionary Type")
            model: [qsTr("Term"), qsTr("Frequency"), qsTr("Pitch"), qsTr("Kanji")]
            currentIndex: page.types.indexOf(library.dictionaryType)
            onActivated: index => library.selectType(page.types[index])
        }

        DictionaryLibraryList {
            width: parent ? parent.width : 0
            libraryModel: library
            flickable: page.flickable
            categories: page.categories
            enabled: !page.dictionaryBusy
        }
    }
}
