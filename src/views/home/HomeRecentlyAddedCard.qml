// SPDX-License-Identifier: GPL-3.0-or-later
//
// Recently added: the five books imported last (HomeViewModel.recentlyAdded),
// each a small cover, its title on one line and "Finished", "Unread" or its
// percentage. A click on an entry opens the book; the card itself opens
// nothing. Entries wrap to another line when the card is narrow.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Niratan

HomeCard {
    id: card

    property var books: []

    signal openRequested(string folder)

    interactive: false
    symbol: "plus"
    caption: qsTr("Recently Added")

    GridLayout {
        Layout.fillWidth: true
        columns: Math.max(1, Math.min(card.books.length,
                                      Math.floor((width + columnSpacing)
                                                 / (Theme.homeRecentEntryMinimumWidth + columnSpacing))))
        columnSpacing: Theme.spacingMd
        rowSpacing: Theme.spacingMd

        Repeater {
            model: card.books

            delegate: HomePressable {
                id: entry

                required property var modelData

                objectName: "homeRecentEntry"
                Layout.fillWidth: true
                Layout.preferredWidth: Theme.homeRecentEntryMinimumWidth
                implicitHeight: entryRow.implicitHeight
                onClicked: card.openRequested(entry.modelData.folder)

                Row {
                    id: entryRow

                    width: entry.width
                    spacing: Theme.spacingSm

                    HomeCover {
                        id: cover

                        width: Theme.homeRecentCoverWidth
                        height: implicitHeight
                        source: entry.modelData.cover ?? ""
                        surroundColor: card.surfaceColor
                    }

                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        width: entryRow.width - cover.width - entryRow.spacing
                        spacing: Theme.spacingXs

                        StyledLabel {
                            width: parent.width
                            text: entry.modelData.title
                            textStyle: Theme.calloutFont
                            weight: Theme.weightSemibold
                            elide: Text.ElideRight
                        }

                        StyledLabel {
                            width: parent.width
                            text: entry.modelData.finished ? qsTr("Finished")
                                : entry.modelData.unread ? qsTr("Unread")
                                : entry.modelData.percent + "%"
                            textStyle: Theme.captionFont
                            secondary: true
                            monospacedDigits: true
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }
    }
}
