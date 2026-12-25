// SPDX-License-Identifier: GPL-3.0-or-later
//
// A search field in a capsule. Return submits and, without a submit button,
// drops focus first, so the caller may take it back; the caller reads `text`.
//
// The field is objectName "field" by default and the clear control
// "clearButton", so the QML load test can reach them.

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Niratan

Item {
    id: searchBar

    property alias text: field.text
    property alias placeholderText: field.placeholderText
    property bool showSubmitButton: false
    property bool submitEnabled: true
    property string fieldObjectName: "field"
    // In a window toolbar the bar takes the toolbar item height so it lines
    // up with the button groups beside it.
    property bool inToolbar: false
    // What the bar floats over, for glass.
    property alias backdrop: capsule.backdrop
    // Whether an input method is composing, which leaves `text` without the
    // word being typed.
    property alias composing: field.inputMethodComposing
    readonly property int verticalInset: Theme.spacingXs
    readonly property int iconSize: 16

    signal submitted()

    function forceActiveFocus() {
        field.forceActiveFocus()
    }

    function selectAll() {
        field.selectAll()
    }

    implicitHeight: inToolbar ? Theme.toolbarItemHeight : Math.max(leadingIcon.implicitHeight, field.implicitHeight,
                             showSubmitButton ? submitButton.implicitHeight : clearButton.implicitHeight)
                             + 2 * verticalInset

    GlassCapsule {
        id: capsule

        color: Theme.toolbarBackground
        anchors.fill: parent
        // A toolbar item starts at its own x, like the button groups beside it.
        anchors.leftMargin: searchBar.inToolbar ? 0
                            : searchBar.showSubmitButton ? Theme.panelHeaderPaddingHorizontal : 20
        anchors.rightMargin: anchors.leftMargin

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 10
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
                font.pixelSize: Theme.fontBody
                placeholderText: ""
                selectByMouse: true
                activeFocusOnTab: true

                onAccepted: {
                    if (!searchBar.showSubmitButton)
                        focus = false
                    searchBar.submitted()
                }
            }

            Item {
                id: clearButton

                objectName: "clearButton"
                implicitWidth: 22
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
