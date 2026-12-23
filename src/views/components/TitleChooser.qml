// SPDX-License-Identifier: GPL-3.0-or-later
//
// Searching a site for a work and picking it from the titles found. The page
// owns the search; `candidates` holds rows of {title, detail}. `namePrefix`
// begins the object names, for tests.

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

FadingScaffold {
    id: chooser

    property string query
    property var candidates: []
    property bool canCancel: false
    property string namePrefix
    property alias placeholderText: search.placeholderText
    // Shown instead of the titles when there are none.
    property string emptyText

    signal searched(string text)
    signal canceled()
    signal chosen(int index)

    // The field's clear button replaces the binding with an empty text.
    function resetField(): void {
        search.text = Qt.binding(() => chooser.query)
    }

    function focusField(): void {
        search.forceActiveFocus()
    }

    Item {
        implicitHeight: search.implicitHeight

        SearchBar {
            id: search

            anchors.left: parent.left
            anchors.right: cancel.visible ? cancel.left : parent.right
            anchors.rightMargin: cancel.visible ? Theme.spacingSm : 0
            height: implicitHeight
            inToolbar: true
            fieldObjectName: chooser.namePrefix + "SearchField"
            text: chooser.query
            onSubmitted: chooser.searched(search.text)
        }

        FormButton {
            id: cancel

            objectName: chooser.namePrefix + "CancelSearch"
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            visible: chooser.canCancel
            text: qsTr("Cancel")
            onClicked: chooser.canceled()
        }
    }

    FormSection {
        visible: chooser.candidates.length > 0
        title: qsTr("Titles")

        Repeater {
            model: chooser.candidates

            delegate: Column {
                id: candidate

                required property int index
                required property var modelData

                width: parent.width

                FormDivider { visible: candidate.index > 0 }
                FormRow {
                    objectName: chooser.namePrefix + "Candidate"
                    label: candidate.modelData.title
                    subtitle: candidate.modelData.detail
                    clickable: true
                    onTapped: chooser.chosen(candidate.index)
                }
            }
        }
    }

    StyledLabel {
        visible: chooser.candidates.length === 0
        width: parent.width
        text: chooser.emptyText
        secondary: true
        wrapMode: Text.WordWrap
        horizontalAlignment: Text.AlignHCenter
    }
}
