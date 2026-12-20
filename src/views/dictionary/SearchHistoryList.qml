// SPDX-License-Identifier: GPL-3.0-or-later
//
// The dictionary page's search history, following Hoshi Reader d7bdfdc
// Features/Dictionary/DictionarySearchView.swift SearchHistoryView.body: a
// plain list of day sections, each headed by the day in footnote semibold
// secondary text, the first with a Clear button; each row a secondary
// magnifying glass and the term, the whole row choosing it. 185bcf5's swipe
// action Delete becomes, on the desktop, a visible Remove control at the
// row's trailing edge and a context menu item Remove.
//
// The page says whether the list shows (`shown`); it fades in and out on one
// Smooth spring, and a row's hover tint fades.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Niratan

Flickable {
    id: list

    // [{day, terms}] from DictionaryPopupModel.searchHistory.
    property var sections: []

    signal selected(string term)
    signal removed(string term)
    signal cleared()

    objectName: "searchHistory"
    // Whether the page shows the list; visibility follows it with the fade.
    property bool shown: true
    visible: shown || reveal.progress > 0
    enabled: shown
    opacity: Math.min(1, reveal.progress)
    transform: RevealTranslate {
        id: reveal

        shown: list.shown
        enterPreset: Spring.Smooth
        exitPreset: Spring.Smooth
    }
    clip: true
    contentWidth: width
    contentHeight: column.height + Theme.spacingLg
    flickableDirection: Flickable.VerticalFlick
    boundsBehavior: Flickable.StopAtBounds
    // Scrolls by wheel and scroll bar only, like the app's other lists.
    acceptedButtons: Qt.NoButton

    ScrollBar.vertical: ScrollBar {}

    Column {
        id: column

        x: Theme.spacingXl
        width: list.width - Theme.spacingXl - Theme.spacingXl

        Repeater {
            model: list.sections

            delegate: Column {
                id: daySection

                required property var modelData
                required property int index

                width: column.width

                RowLayout {
                    objectName: "searchHistoryHeader"
                    width: daySection.width
                    height: implicitHeight + (daySection.index === 0 ? Theme.spacingXs : Theme.spacingMd)
                            + Theme.spacingXs

                    StyledLabel {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignBottom
                        Layout.bottomMargin: Theme.spacingXs
                        text: daySection.modelData.day
                        textStyle: Theme.footnoteFont
                        weight: Theme.weightSemibold
                        secondary: true
                        elide: Text.ElideRight
                    }

                    LinkButton {
                        objectName: "searchHistoryClear"
                        visible: daySection.index === 0
                        Layout.alignment: Qt.AlignBottom
                        Layout.bottomMargin: Theme.spacingXs
                        small: true
                        text: qsTr("Clear")
                        onClicked: list.cleared()
                    }
                }

                Repeater {
                    model: daySection.modelData.terms

                    delegate: Item {
                        id: row

                        required property string modelData

                        objectName: "searchHistoryRow"
                        width: daySection.width
                        height: Math.max(Theme.rowMinHeight, rowContent.implicitHeight)

                        StateTint {
                            hovered: hover.hovered
                        }

                        Rectangle {
                            anchors.bottom: parent.bottom
                            width: parent.width
                            height: Theme.hairlineWidth
                            color: Theme.separator
                        }

                        RowLayout {
                            id: rowContent

                            anchors.fill: parent
                            spacing: Theme.spacingSm

                            Icon {
                                objectName: "searchHistoryIcon"
                                name: "magnifyingglass"
                                size: Theme.glyphSize
                                color: Theme.textSecondary
                            }

                            StyledLabel {
                                Layout.fillWidth: true
                                Layout.leftMargin: Theme.spacingXs
                                text: row.modelData
                                elide: Text.ElideRight
                            }

                            GlyphButton {
                                objectName: "searchHistoryRemove"
                                glyph: "xmark"
                                filled: false
                                glyphColor: Theme.textSecondary
                                Accessible.name: qsTr("Remove")
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("Remove")
                                onClicked: list.removed(row.modelData)
                            }
                        }

                        HoverHandler {
                            id: hover

                            cursorShape: Qt.PointingHandCursor
                        }

                        TapHandler {
                            gesturePolicy: TapHandler.ReleaseWithinBounds
                            onTapped: list.selected(row.modelData)
                        }

                        TapHandler {
                            acceptedButtons: Qt.RightButton
                            gesturePolicy: TapHandler.ReleaseWithinBounds
                            onTapped: menu.popup()
                        }

                        Menu {
                            id: menu

                            popupType: Popup.Item

                            MenuItem {
                                objectName: "searchHistoryRemoveAction"
                                text: qsTr("Remove")
                                onTriggered: list.removed(row.modelData)
                            }
                        }
                    }
                }
            }
        }
    }
}
