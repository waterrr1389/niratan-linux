// SPDX-License-Identifier: GPL-3.0-or-later
//
// The page has at most one lookup card (HostedLookupCard): a selection in the
// results replaces it.
//
// The results view exposes no drag or scroll offset for pull-down to clear.
//
// The web view of the results needs the web profile, whose set-up holds the
// event loop. The page opens without the view and gets it once the shell has
// set up the profile, or with the first results if they come earlier.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtWebChannel
import Niratan

Item {
    id: page

    // Room the window asks for at the leading edge, where its sidebar toggle
    // floats while the main sidebar is collapsed.
    property real toolbarInset: 0
    // Room the window asks for at the toolbar row's trailing end, where its
    // window buttons sit.
    property real toolbarTrailingInset: 0

    // The results' web view; null until the web profile is set up.
    readonly property DictionaryWebView view: viewLoader.item as DictionaryWebView

    // The mining model whose command ran last drives the toast: the results'
    // own, or the card's.
    property bool cardToasts: false
    readonly property MiningViewModel toastMining: page.cardToasts ? card.toastMining : mining

    // runLookup, from the bar or a search history row (onSelect sets the
    // query first).
    function search(text) {
        if (searchBar.text !== text)
            searchBar.text = text
        card.close()
        model.lookup(text)
        page.focusSearch()
    }

    // The next word typed replaces the one in the field.
    function focusSearch() {
        searchBar.forceActiveFocus()
        searchBar.selectAll()
    }

    // A card that held the keyboard leaves it to the results beneath.
    function closeCard() {
        const held = card.activeFocus
        card.close()
        if (held)
            page.view.forceActiveFocus()
        page.view?.runJavaScript("window.hoshiSelection?.clearSelection()")
    }

    DictionaryPopupModel {
        id: model
        objectName: "popupModel"
        page: true
        dark: Theme.dark
        background: Theme.windowBackground
        textColor: Theme.popupText
        accent: Theme.popupAccent
    }

    MiningViewModel {
        id: mining
        onReplyReady: (requestId, payload) => dictionaryBridge.replyReady(requestId, payload)
        onAnkiNoteButtonRequested: (entryIndex, noteId) => {
            page.view?.runJavaScript("window.hoshiShowAnkiNoteButton?.(" + entryIndex + ", '" + noteId + "');")
        }
    }

    QtObject {
        id: dictionaryBridge
        objectName: "dictionaryBridge"
        WebChannel.id: "dictionaryBridge"
        signal replyReady(int requestId, var payload)

        function playWordAudio(url: string): void {
            model.playWordAudio(url)
        }

        function showAudioSourceMenu(data: var): void {
            model.showAudioSourceMenu(data)
        }

        function rememberRecording(data: var): void {
            model.rememberRecording(data)
        }

        function mineEntry(requestId: int, content: var): void {
            page.view.lastMiningRequest = Math.max(page.view.lastMiningRequest, requestId)
            mining.mineEntry(requestId, content)
        }

        function duplicateCheck(requestId: int, word: var): void {
            page.view.lastMiningRequest = Math.max(page.view.lastMiningRequest, requestId)
            mining.duplicateCheck(requestId, word)
        }

        function openAnkiNote(noteIds: var): void {
            mining.openAnkiNote(noteIds)
        }

        // A mine from the results posts its feedback first, so the toast
        // follows the results again after the card's commands.
        function miningFeedback(result: var): void {
            page.cardToasts = false
            mining.miningFeedback(result)
        }

        // The page's own links, selections and entry fetches answer from the
        // popup model.
        function getEntries(requestId: int, data: var): void {
            dictionaryBridge.replyReady(requestId, model.getEntries(data.start, data.count))
        }

        function lookupRedirect(requestId: int, query: var): void {
            dictionaryBridge.replyReady(requestId, model.lookupRedirect(String(query)))
        }

        function queryTextSelected(requestId: int, data: var): void {
            dictionaryBridge.replyReady(requestId, model.queryTextSelected(String(data.text)))
        }

        // The card sits over the results, so a selection in the results starts
        // a new lookup there.
        function textSelected(data: var): void {
            const rect = data.rect
            const origin = page.view.mapToItem(page, rect.x, rect.y)
            card.lookup(String(data.text), String(data.sentence),
                        Qt.rect(origin.x, origin.y, rect.width, rect.height))
            if (card.open)
                page.view.runJavaScript("window.hoshiSelection?.highlightSelection("
                                        + Array.from(card.matchedText).length + ")")
        }

        function popupTapped(): void {
            if (card.open)
                page.closeCard()
        }
    }

    SearchBar {
        id: searchBar

        readonly property bool emptied: text === "" && !composing

        objectName: "searchBar"
        inToolbar: true
        x: Theme.libraryToolbarInset + page.toolbarInset
        y: Theme.spacingSm
        width: Math.max(0, page.width - x - Theme.libraryToolbarInset - page.toolbarTrailingInset)
        onSubmitted: page.search(searchBar.text)
        // An emptied field asks for nothing, so the history returns.
        onEmptiedChanged: {
            if (emptied && model.lastQuery !== "")
                page.search("")
        }
    }

    Item {
        id: resultsArea

        x: 0
        y: searchBar.y + searchBar.height
        width: page.width
        height: Math.max(0, page.height - y)

        Loader {
            id: viewLoader

            anchors.fill: parent
            active: WebProfileSetup.ready

            sourceComponent: DictionaryWebView {
                id: view

                objectName: "results"
                // The results fade in and out as one piece, through a layer only
                // while they fade; a new search swaps the document in place.
                visible: model.hasResults || resultsReveal.progress > 0
                enabled: model.hasResults
                opacity: Math.max(Theme.webViewLeastOpacity, Math.min(1, resultsReveal.progress))
                layer.enabled: resultsReveal.progress > 0 && resultsReveal.progress < 1
                transform: RevealTranslate {
                    id: resultsReveal

                    shown: model.hasResults
                }
                backgroundColor: Theme.windowBackground
                bridge: dictionaryBridge
                popupModel: model
                miningModel: mining

                AudioSourceMenu {
                    popupModel: model
                    webView: view
                }
            }
        }

        AudioErrorLabel {
            visible: model.hasResults && model.audioError.length > 0
            text: model.audioError
            surfaceColor: Theme.windowBackground
        }

        UnavailableView {
            objectName: "noResults"
            anchors.centerIn: parent
            width: Math.min(Theme.unavailableWidth, parent.width - 2 * Theme.spacingSm)
            visible: model.lastQuery !== "" && !model.hasResults && model.error === ""
            symbol: "magnifyingglass"
            title: qsTr("No Results")
            message: qsTr("No results for “%1”.").arg(model.lastQuery)
        }

        StyledLabel {
            anchors.centerIn: parent
            visible: !model.hasResults && model.error.length > 0
            width: parent.width - 2 * Theme.spacingXl
            text: model.error
            color: Theme.popupDanger
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
        }

        Connections {
            target: model

            function onHtmlChanged() {
                if (model.html.length > 0) {
                    WebProfileSetup.prepare()
                    page.view.showDocument(model.html)
                }
            }
        }

        // Nothing searched and no history: the section's glyph, faint, fading
        // with the history's spring.
        Icon {
            id: emptyGlyph

            readonly property bool shown: model.lastQuery === "" && !model.hasResults
                                          && model.searchHistory.length === 0

            objectName: "emptyGlyph"
            anchors.centerIn: parent
            name: "character.book.closed"
            size: Theme.unavailableGlyph
            color: Theme.textTertiary
            visible: emptyGlyph.shown || emptyReveal.progress > 0
            opacity: Math.min(1, emptyReveal.progress)
            transform: RevealTranslate {
                id: emptyReveal

                shown: emptyGlyph.shown
            }
        }

        SearchHistoryList {
            anchors.fill: parent
            shown: model.lastQuery === "" && model.searchHistory.length > 0
            sections: model.searchHistory
            onSelected: term => page.search(term)
            onRemoved: term => model.removeSearchTerm(term)
            onCleared: model.clearSearchHistory()
        }
    }

    HostedLookupCard {
        id: card

        anchors.fill: parent
        z: 1
        cardObjectName: "dictionaryLookupSurface"
        onDismissRequested: page.closeCard()
        onCommandIssued: page.cardToasts = true
    }

    AnkiMiningToast {
        backdrop: page.view?.visible ? page.view : null
        objectName: "miningToast"
        status: page.toastMining.toastStatus
        message: page.toastMining.toastMessage
        topInset: searchBar.y + searchBar.height
    }
}
