// SPDX-License-Identifier: GPL-3.0-or-later
//
// The page has at most one lookup card: a selection in the results replaces it,
// and a selection inside it is looked up in the same card as one more history
// step. The card shows its action bar while `popupActionBar` is on or it has
// history, so nested steps stay navigable with default settings.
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

    // The mining model whose command ran last drives the toast.
    property MiningViewModel toastMining: mining
    // The card's last mining request id: a rebuilt card continues after it,
    // so replies still pending on cardMining cannot settle its requests.
    property int cardMiningRequest: 0
    // Where the selection that opened the card sits, in page coordinates.
    property rect cardAnchor
    // Whether the lookup card exists: from its first results until its exit
    // ends.
    property bool cardKept: false

    // The card over the results takes the new lookup; a lookup without entries
    // leaves no card.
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

    // The card's own models, declared after the page's so the page's model
    // stays the first DictionaryPopupModel the page holds.
    DictionaryPopupModel {
        id: cardModel
        dark: Theme.dark
        background: Theme.popupBackground
        textColor: Theme.popupText
        accent: Theme.popupAccent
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
            page.toastMining = mining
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
        inToolbar: true
        x: Theme.libraryToolbarInset + page.toolbarInset
        y: Theme.spacingSm
        width: Math.max(0, page.width - x - Theme.libraryToolbarInset - page.toolbarTrailingInset)
        onSubmitted: page.search(searchBar.text)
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
                    enterPreset: Spring.Smooth
                    exitPreset: Spring.Smooth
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

        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            padding: Theme.spacingSm
            visible: model.hasResults && model.audioError.length > 0
            text: model.audioError
            color: Theme.popupDanger
            background: Rectangle { color: Theme.windowBackground }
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
                enterPreset: Spring.Smooth
                exitPreset: Spring.Smooth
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

    // The card exists only while it has results or is closing, so the page
    // holds no second document, bridge or audio menu without one. The card
    // clears cardKept when its exit ends.
    Connections {
        target: cardModel

        function onHtmlChanged() {
            if (cardModel.hasResults)
                page.cardKept = true
        }
    }

    Repeater {
        model: page.cardKept ? 1 : 0

        ReaderLookupSurface {
            id: cardSurface

            objectName: "dictionaryLookupSurface"
            vertical: false
            fullWidth: false
            z: 1
            shown: cardModel.hasResults
            popupModel: cardModel
            miningModel: cardMining
            selectionAnchor: page.cardAnchor
            // A nested step mines the selection's sentence.
            stepMining: sentence => {
                const stepModel = stepMiningComponent.createObject(page) as MiningViewModel
                stepModel.setContext(sentence, "", "", "")
                return stepModel
            }
            releaseMining: stepModel => {
                if (page.toastMining === stepModel)
                    page.toastMining = cardMining
                // A mine still in flight toasts on the card's own model.
                stepModel.setFeedbackTarget(cardMining)
                stepModel.destroy()
            }
            Component.onCompleted: {
                cardSurface.lastMiningRequest = page.cardMiningRequest
                showResults(cardModel.html)
            }
            onLastMiningRequestChanged: page.cardMiningRequest =
                Math.max(page.cardMiningRequest, cardSurface.lastMiningRequest)
            onDismissRequested: page.closeCard()
            onExitFinished: page.cardKept = false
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
