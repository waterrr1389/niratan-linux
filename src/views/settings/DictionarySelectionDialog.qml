// SPDX-License-Identifier: GPL-3.0-or-later
// DictionaryView.swift: RecommendedDictionarySelectionSheet and
// DictionaryUpdateSelectionSheet.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import Niratan

Dialog {
    id: dialog

    required property var entries
    required property string actionText
    property bool updates: false
    property var selection: []
    signal confirmed(var selected)

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(Theme.dialogWidth, parent ? parent.width : Theme.dialogWidth)
    modal: true

    function key(entry): string {
        return updates ? JSON.stringify([entry.type, entry.title]) : entry.id
    }

    function selectAll() {
        selection = entries.map(entry => key(entry))
    }

    function setSelected(entry, checked: bool) {
        const id = key(entry)
        selection = checked ? selection.concat([id]) : selection.filter(value => value !== id)
    }

    onAboutToShow: selectAll()

    contentItem: ScrollView {
        implicitHeight: Math.min(Theme.dialogEditorHeight, card.implicitHeight)
        contentWidth: availableWidth
        contentHeight: card.implicitHeight
        clip: true

        FormSection {
            id: card
            width: dialog.availableWidth
            title: qsTr("Dictionaries")

            Repeater {
                model: dialog.entries
                delegate: Column {
                    id: entryRow
                    required property var modelData
                    required property int index
                    readonly property string recommendationId: dialog.updates ? "" : modelData.id
                    readonly property string candidateTitle: dialog.updates ? modelData.title : ""
                    readonly property string candidateRevision: dialog.updates ? modelData.revision : ""
                    readonly property bool selected: dialog.selection.indexOf(dialog.key(modelData)) >= 0
                    objectName: dialog.updates ? "updateCandidateRow" : "recommendedDictionaryRow"
                    width: card.width

                    FormDivider { visible: entryRow.index > 0 }
                    FormRow {
                        label: dialog.updates ? entryRow.candidateTitle : entryRow.modelData.name
                        subtitle: entryRow.candidateRevision
                        clickable: true
                        onTapped: dialog.setSelected(entryRow.modelData, !entryRow.selected)

                        StyledLabel {
                            anchors.verticalCenter: parent.verticalCenter
                            text: entryRow.modelData.type
                            textStyle: Theme.footnoteFont
                            secondary: true
                        }
                        ToggleSwitch {
                            objectName: dialog.updates ? "toggleUpdateCandidate"
                                                       : "toggleRecommendedDictionary"
                            checked: entryRow.selected
                            Accessible.name: dialog.updates ? entryRow.candidateTitle
                                                            : entryRow.modelData.name
                            onToggled: {
                                dialog.setSelected(entryRow.modelData, checked)
                                checked = Qt.binding(() => entryRow.selected)
                            }
                        }
                    }
                }
            }
        }
    }

    footer: DialogButtonBox {
        Button {
            objectName: dialog.updates ? "selectAllUpdateCandidates" : "selectAllRecommended"
            text: dialog.selection.length === dialog.entries.length ? qsTr("Clear") : qsTr("Select All")
            DialogButtonBox.buttonRole: DialogButtonBox.ResetRole
            onClicked: {
                if (dialog.selection.length === dialog.entries.length)
                    dialog.selection = []
                else
                    dialog.selectAll()
            }
        }
        Button {
            text: qsTr("Cancel")
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            onClicked: dialog.close()
        }
        Button {
            objectName: dialog.updates ? "updateSelectedDictionaries" : "downloadRecommendedDictionaries"
            text: dialog.actionText
            highlighted: true
            enabled: dialog.selection.length > 0
            DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            onClicked: {
                const selected = dialog.entries.filter(entry =>
                    dialog.selection.indexOf(dialog.key(entry)) >= 0)
                dialog.close()
                dialog.confirmed(selected)
            }
        }
    }
}
