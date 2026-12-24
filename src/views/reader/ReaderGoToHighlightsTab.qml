// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Niratan

Item {
    id: root

    signal jumpRequested()

    ClickGuard {
        id: once
    }

    ReaderGoToList {
        model: ReaderViewModel.highlights
        section.property: "label"
        section.delegate: ListSectionHeader {
            required property string section
            width: ListView.view.width - ListView.view.rightMargin
            // An unnamed chapter has no header.
            visible: section.length > 0
            height: visible ? implicitHeight : 0
            compact: true
            title: section
        }

        delegate: InspectorListRow {
            id: highlightRow
            required property var modelData
            width: ListView.view.width - ListView.view.rightMargin
            objectName: "goToHighlightRow"

            hasContextMenu: true
            onContextMenuRequested: highlightMenu.popup()

            onClicked: {
                ReaderViewModel.jumpToCharacter(highlightRow.modelData.character);
                root.jumpRequested();
            }

            contentItem: RowLayout {
                spacing: Theme.spacingSm

                Rectangle {
                    objectName: "highlightColor"
                    Layout.fillHeight: true
                    Layout.topMargin: Theme.readerListSpacing
                    Layout.bottomMargin: Theme.readerListSpacing
                    implicitWidth: Theme.readerHighlightWidth
                    radius: Theme.focusRingWidth
                    color: Theme.readerHighlightColors[highlightRow.modelData.color]
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.readerListDetailSpacing

                    StyledLabel {
                        Layout.fillWidth: true
                        text: highlightRow.modelData.text.trim()
                        textStyle: Theme.calloutFont
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        maximumLineCount: 4
                        elide: Text.ElideRight
                    }

                    StyledLabel {
                        Layout.fillWidth: true
                        text: ReaderViewModel.positionTextAt(highlightRow.modelData.character)
                        secondary: true
                        textStyle: Theme.caption2Font
                        elide: Text.ElideRight
                    }
                }

                GlyphButton {
                    objectName: "highlightDelete"
                    glyph: "trash"
                    glyphColor: Theme.popupDanger
                    filled: false
                    diameter: Theme.smallGlyphButtonDiameter
                    Accessible.name: qsTr("Delete")
                    onClicked: once.run(() => ReaderViewModel.removeHighlight(highlightRow.modelData.id))
                }
            }

            Menu {
                id: highlightMenu
                MenuItem {
                    text: qsTr("Delete")
                    onTriggered: ReaderViewModel.removeHighlight(highlightRow.modelData.id)
                }
            }
        }
    }

    ListStatus {
        visible: ReaderViewModel.highlights.length === 0
        text: qsTr("No Highlights")
        symbol: "highlighter"
    }

    PageNotice {
        count: ReaderViewModel.removedHighlightCount
        describe: count => count === 1 ? qsTr("Highlight Deleted")
                                       : qsTr("%1 Highlights Deleted").arg(count)
        onUndoRequested: ReaderViewModel.undoRemoveHighlight()
        onExpired: ReaderViewModel.finishRemoveHighlight()
    }
}
