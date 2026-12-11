// SPDX-License-Identifier: GPL-3.0-or-later
//
// The dictionary detail page: one capsule search bar at the top and the popup
// document below it, following Features/Dictionary/DictionarySearchView.swift
// `body` (the `safeAreaInset` search bar above `PopupWebView`),
// `DictionarySearchBar.body`, `CustomSearchField.body` and
// Features/Dictionary/DictionarySearchTextFieldBridge.swift (a borderless,
// transparent, single-line field), through
// NativeMac/NativeReuseViews.swift `NativeDictionaryReuseView.body` inside
// NativeMac/NativeMacDetailView.swift `body`.
//
// The page has no title band, back control or toolbar: the section is chosen
// in the shell sidebar and the bar is the page's first content, spanning the
// width above the results. Return submits once with the text as typed; the
// model trims it, so an empty or whitespace-only query clears the results.
//
// The page owns the shell's toolbar row, so the shell leaves no 52 px strip
// above it. A Theme.spacingSm gap above the bar stands in for the macOS window
// toolbar band that Swift's top safe-area inset sits below (Decision D1); the
// results surface and the mining toast start at the bar's bottom. While the
// main sidebar is collapsed the window passes `toolbarInset` 44 and the bar
// starts at that x, leaving the floating sidebar toggle clear of the capsule
// and field.
// `NativeGlassPageBackground` and `NativeGlassTopScrim` stay the shell's solid
// window background (PLAN.md keeps glass a solid surface), and
// `SearchResetInset` (pull down to clear or show the keyboard) is not ported:
// WebEngine reports no scroll-offset or drag callbacks.
//
// The mining toast is a Linux addition (Decision D2): Swift's `onMine` awaits
// `mineAnkiEntry` and drops the result, so the Mac page shows no feedback.
//
// The lookup card (`NativeDictionaryPopupView`): a selection in the results
// document replaces the card over the results with a new lookup
// (`handleTextSelection`, `closePopups`); one without entries closes it. A
// selection inside the card is looked up in the same card as one more history
// step, an owner decision that departs from `nestedPopups` and
// PopupPresentationCoordinator.present, so the page shows at most one card.
// The results document itself keeps its inline link and query history in the
// script and shows no chevrons. The card shows its action bar while
// `popupActionBar` is on or it has history, as PopupView.swift's
// showsActionBar does; this departs from NativeDictionaryPopupView, whose bar
// follows `popupActionBar` alone, for the same owner decision, so nested
// steps can be navigated with default settings. Without the bar, a tap in the
// results outside the card closes it. A new search, a tap in
// the results that hits no word and closing the card return to the unchanged
// results.
//
// Search history (Hoshi Reader d7bdfdc, 185bcf5): while no query shows
// (lastQuery empty) and the history is not empty, SearchHistoryList covers the
// results area; choosing a term puts it in the bar and searches it.
//
// Not ported: the swipe back/forward gesture, `initialQuery`/`shouldFocus` (the Linux app has
// no `hoshi://` open route) and the dictionary entry shortcuts (no global
// shortcut manager outside the reader).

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

    // The mining model whose command ran last drives the toast.
    property MiningViewModel toastMining: mining
    // Where the selection that opened the card sits, in page coordinates.
    property rect cardAnchor

    // DictionarySearchView.handleTextSelection: the card over the results
    // takes the new lookup; one without entries leaves no card.
    function openCard(text, sentence, anchor) {
        cardMining.setContext(sentence, "", "", "")
        page.cardAnchor = anchor
        cardModel.lookup(text)
    }

    // runLookup, from the bar or a search history row (onSelect sets the
    // query first).
    function search(text) {
        if (searchBar.text !== text)
            searchBar.text = text
        cardModel.clear()
        model.lookup(text)
    }

    function closeCard() {
        cardModel.clear()
        view.runJavaScript("window.hoshiSelection?.clearSelection()")
    }

    DictionaryPopupModel {
        id: model
        objectName: "popupModel"
        page: true
        dark: Theme.dark
        background: Theme.windowBackground
        textColor: Theme.popupText
    }

    MiningViewModel {
        id: mining
        onReplyReady: (requestId, payload) => dictionaryBridge.replyReady(requestId, payload)
        onAnkiNoteButtonRequested: (entryIndex, noteId) => {
            view.runJavaScript("window.hoshiShowAnkiNoteButton?.(" + entryIndex + ", '" + noteId + "');")
        }
    }

    // The card's own models, declared after the page's so the page's model
    // stays the first DictionaryPopupModel the page holds.
    DictionaryPopupModel {
        id: cardModel
        dark: Theme.dark
        background: Theme.popupBackground
        textColor: Theme.popupText
    }

    MiningViewModel {
        id: cardMining
    }

    Component {
        id: stepMiningComponent

        MiningViewModel {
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

        function mineEntry(requestId: int, content: var): void {
            view.lastMiningRequest = Math.max(view.lastMiningRequest, requestId)
            mining.mineEntry(requestId, content)
        }

        function duplicateCheck(requestId: int, word: var): void {
            view.lastMiningRequest = Math.max(view.lastMiningRequest, requestId)
            mining.duplicateCheck(requestId, word)
        }

        function openAnkiNote(noteIds: var): void {
            mining.openAnkiNote(noteIds)
        }

        function miningFeedback(result: var): void {
            mining.miningFeedback(result)
        }

        // PopupWebView.Coordinator's inline lookup handlers: the page's own
        // links, selections and entry fetches answer from the popup model.
        function getEntries(requestId: int, data: var): void {
            dictionaryBridge.replyReady(requestId, model.getEntries(data.start, data.count))
        }

        function lookupRedirect(requestId: int, query: var): void {
            dictionaryBridge.replyReady(requestId, model.lookupRedirect(String(query)))
        }

        function queryTextSelected(requestId: int, data: var): void {
            dictionaryBridge.replyReady(requestId, model.queryTextSelected(String(data.text)))
        }

        // DictionarySearchView.handleTextSelection: the card sits over the
        // results, so a selection in the results starts a new lookup there.
        function textSelected(data: var): void {
            const rect = data.rect
            const origin = view.mapToItem(page, rect.x, rect.y)
            page.openCard(String(data.text), String(data.sentence),
                          Qt.rect(origin.x, origin.y, rect.width, rect.height))
        }

        function popupTapped(): void {
            if (cardModel.hasResults)
                page.closeCard()
        }
    }

    SearchBar {
        id: searchBar

        objectName: "searchBar"
        x: page.toolbarInset
        y: Theme.spacingSm
        width: page.width - page.toolbarInset
        onSubmitted: page.search(searchBar.text)
    }

    Item {
        id: resultsArea

        x: 0
        y: searchBar.y + searchBar.height
        width: page.width
        height: Math.max(0, page.height - y)

        DictionaryWebView {
            id: view

            objectName: "results"
            anchors.fill: parent
            visible: model.hasResults
            backgroundColor: Theme.windowBackground
            bridge: dictionaryBridge
            popupModel: model
            miningModel: mining
        }

        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            padding: Theme.spacingSm
            visible: model.hasResults && model.audioError.length > 0
            text: model.audioError
            color: Theme.popupDanger
            background: Rectangle { color: Theme.windowBackground }
        }

        AudioSourceMenu {
            popupModel: model
            webView: view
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
                    view.showDocument(model.html)
                }
            }

        }

        // DictionarySearchView's overlay: the history while no query shows.
        SearchHistoryList {
            anchors.fill: parent
            visible: model.lastQuery === "" && model.searchHistory.length > 0
            sections: model.searchHistory
            onSelected: term => page.search(term)
            onRemoved: term => model.removeSearchTerm(term)
            onCleared: model.clearSearchHistory()
        }
    }

    // The card exists only while it has results, so the page holds no
    // second document, bridge or audio menu without one.
    Repeater {
        model: cardModel.hasResults ? 1 : 0

        ReaderLookupSurface {
            id: cardSurface

            objectName: "dictionaryLookupSurface"
            vertical: false
            fullWidth: false
            z: 1
            popupModel: cardModel
            miningModel: cardMining
            selectionAnchor: page.cardAnchor
            // A nested step mines the selection's sentence, as Swift's child
            // popup does.
            stepMining: sentence => {
                const stepModel = stepMiningComponent.createObject(page) as MiningViewModel
                stepModel.setContext(sentence, "", "", "")
                return stepModel
            }
            releaseMining: stepModel => {
                if (page.toastMining === stepModel)
                    page.toastMining = cardMining
                stepModel.destroy()
            }
            Component.onCompleted: showResults(cardModel.html)
            onDismissRequested: page.closeCard()
            onCommandIssued: page.toastMining = cardSurface.activeMining

            Connections {
                target: cardModel

                function onHtmlChanged() {
                    if (cardModel.hasResults)
                        cardSurface.showResults(cardModel.html)
                }
            }
        }
    }

    AnkiMiningToast {
        objectName: "miningToast"
        status: page.toastMining.toastStatus
        message: page.toastMining.toastMessage
        topInset: searchBar.y + searchBar.height
    }
}
