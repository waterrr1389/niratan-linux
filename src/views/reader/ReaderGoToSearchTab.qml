// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Niratan

Item {
    id: root

    signal jumpRequested()

    // The last search, which the reader page keeps while this tab is gone; its
    // results stay with the reader's model.
    property string submittedQuery: ""
    signal querySubmitted(string query)

    Component.onCompleted: searchField.text = root.submittedQuery

    function runSearch() {
        if (!ReaderViewModel.hasSearchableText(searchField.text)) {
            clearSearch();
            return;
        }
        root.querySubmitted(searchField.text);
        ReaderViewModel.searchBook(searchField.text);
    }

    function clearSearch() {
        root.querySubmitted("");
        ReaderViewModel.clearBookSearch();
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        SearchBar {
            id: searchField
            Layout.fillWidth: true
            Layout.bottomMargin: Theme.readerListInset
            fieldObjectName: "goToSearchField"
            placeholderText: qsTr("Search in this book")
            showSubmitButton: true
            submitEnabled: ReaderViewModel.hasSearchableText(text)
                           && ReaderViewModel.searchState !== 1
            onSubmitted: root.runSearch()
            onTextChanged: {
                if (!ReaderViewModel.hasSearchableText(text))
                    root.clearSearch();
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            ListStatus {
                visible: text.length > 0
                symbol: "magnifyingglass"
                busy: ReaderViewModel.searchState === 1
                text: {
                    const state = ReaderViewModel.searchState;
                    if (state === 0 && root.submittedQuery.length === 0)
                        return qsTr("Enter text to search this book");
                    if (state === 1)
                        return qsTr("Searching…");
                    if (state === 3)
                        return qsTr("Could not search this book");
                    if (state === 2 && root.submittedQuery.length > 0
                            && ReaderViewModel.searchResults.length === 0)
                        return qsTr("No matches");
                    return "";
                }
            }

            ReaderGoToList {
                visible: ReaderViewModel.searchResults.length > 0
                model: ReaderViewModel.searchResults

                // Results arrive in spine order and the first of each run under one chapter
                // label carries groupCount (reader::search_group_counts), so a header goes
                // above it.
                delegate: ColumnLayout {
                    id: searchItem
                    required property var modelData
                    width: ListView.view.width - ListView.view.rightMargin
                    spacing: Theme.readerListSpacing

                    ListSectionHeader {
                        Layout.fillWidth: true
                        visible: searchItem.modelData.groupCount > 0
                        objectName: "goToSearchSection"
                        compact: true
                        title: searchItem.modelData.label.length > 0
                               ? searchItem.modelData.label : qsTr("Untitled Chapter")
                        countText: searchItem.modelData.groupCount === 1
                                   ? qsTr("1 result")
                                   : qsTr("%1 results").arg(searchItem.modelData.groupCount)
                    }

                    InspectorListRow {
                        id: searchRow
                        readonly property var modelData: searchItem.modelData
                        Layout.fillWidth: true
                        objectName: "goToSearchRow"

                        onClicked: {
                            ReaderViewModel.jumpToCharacter(searchRow.modelData.character);
                            root.jumpRequested();
                        }
                        contentItem: ColumnLayout {
                            spacing: Theme.readerListDetailSpacing

                            StyledLabel {
                                Layout.fillWidth: true
                                textFormat: Text.RichText
                                wrapMode: Text.Wrap
                                maximumLineCount: 3
                                text: searchRow.modelData.before
                                      + "<span style=\"background-color:" + Theme.readerSearchMatch
                                      + "\">" + searchRow.modelData.match + "</span>"
                                      + searchRow.modelData.after
                                textStyle: Theme.calloutFont
                            }

                            StyledLabel {
                                Layout.fillWidth: true
                                text: ReaderViewModel.positionTextAt(searchRow.modelData.character)
                                secondary: true
                                textStyle: Theme.caption2Font
                                monospacedDigits: true
                                elide: Text.ElideRight
                            }
                        }

                    }
                }
            }
        }
    }
}
