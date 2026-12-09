// SPDX-License-Identifier: GPL-3.0-or-later
//
// The dictionary search bar, following Features/Dictionary/DictionarySearchView.swift
// `DictionarySearchBar.body` and Features/Dictionary/CustomSearchField.swift
// `CustomSearchField`. One row inside the capsule: a secondary magnifier, a
// borderless text field that fills the row, and a clear control shown while
// the text is not empty. Return submits and drops focus; the caller reads
// `text`.
//
// On a page (no toolbar, no submit button) the bar departs from
// DictionarySearchBar's 12 pt vertical padding and body-size text by an
// owner decision: Linux toolbar items are taller than macOS ones, so at the
// Swift values the page bar came out only a few pixels taller than the
// library's toolbar field and read as a misalignment. It takes the
// pageSearch metrics and title-size text instead.
//
// The field is objectName "field" and the clear control objectName
// "clearButton", so the QML load test can reach them. `placeholderText` is
// empty by default, as CustomSearchField's TextField("") is; the video library
// passes "Search Videos".

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Niratan

Item {
    id: searchBar

    property alias text: field.text
    property alias placeholderText: field.placeholderText
    // ReaderGoToView.swift searchTab uses a trailing submit button instead.
    property bool showSubmitButton: false
    property bool submitEnabled: true
    property string fieldObjectName: "field"
    // In a window toolbar the bar takes the toolbar item height so it lines
    // up with the button groups beside it.
    property bool inToolbar: false
    // Without a toolbar or submit button the bar is a page's main search
    // field: larger text and more room, so it does not read as a toolbar
    // field that came out a few pixels too tall.
    readonly property bool pageField: !showSubmitButton && !inToolbar
    readonly property int verticalInset: pageField ? Theme.pageSearchVerticalPadding
                                                   : Theme.spacingXs
    readonly property int iconSize: pageField ? Theme.pageSearchIconSize : 16

    signal submitted()

    function forceActiveFocus() {
        field.forceActiveFocus()
    }

    implicitHeight: inToolbar ? Theme.toolbarItemHeight : Math.max(leadingIcon.implicitHeight, field.implicitHeight,
                             showSubmitButton ? submitButton.implicitHeight : clearButton.implicitHeight)
                             + 2 * verticalInset

    GlassCapsule {
        anchors.fill: parent
        // A toolbar item starts at its own x, like the button groups beside it.
        anchors.leftMargin: searchBar.inToolbar ? 0
                            : searchBar.showSubmitButton ? Theme.panelHeaderPaddingHorizontal : 20
        anchors.rightMargin: anchors.leftMargin

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: searchBar.pageField ? Theme.pageSearchHorizontalPadding : 10
            anchors.rightMargin: anchors.leftMargin
            anchors.topMargin: searchBar.verticalInset
            anchors.bottomMargin: searchBar.verticalInset
            spacing: 10

            Icon {
                id: leadingIcon

                name: "magnifyingglass"
                size: searchBar.iconSize
                color: Theme.textSecondary
                Layout.alignment: Qt.AlignVCenter
            }

            TextField {
                id: field

                objectName: searchBar.fieldObjectName
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                background: null
                padding: 0
                leftPadding: 0
                rightPadding: 0
                topPadding: 0
                bottomPadding: 0
                color: Theme.textPrimary
                font.pixelSize: searchBar.pageField ? Theme.fontTitle : Theme.fontBody
                placeholderText: ""
                selectByMouse: true
                activeFocusOnTab: true

                onAccepted: {
                    searchBar.submitted()
                    if (!searchBar.showSubmitButton)
                        focus = false
                }
            }

            Item {
                id: clearButton

                objectName: "clearButton"
                implicitWidth: searchBar.pageField ? Theme.pageSearchClearSize : 22
                implicitHeight: implicitWidth
                visible: !searchBar.showSubmitButton && field.text.length > 0
                Layout.alignment: Qt.AlignVCenter

                signal clicked()

                onClicked: {
                    field.text = ""
                    searchBar.forceActiveFocus()
                }

                TapHandler {
                    gesturePolicy: TapHandler.ReleaseWithinBounds
                    onTapped: clearButton.clicked()
                }

                Icon {
                    anchors.centerIn: parent
                    name: "xmark.circle.fill"
                    size: searchBar.iconSize
                    color: Theme.textSecondary
                }
            }

            IconButton {
                id: submitButton

                visible: searchBar.showSubmitButton
                enabled: searchBar.submitEnabled
                icon: "magnifyingglass"
                diameter: Theme.closeButtonDiameter
                accessibleName: qsTr("Search")
                onClicked: searchBar.submitted()
            }
        }
    }
}
