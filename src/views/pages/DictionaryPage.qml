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
// Nested popups (`nestedPopups`, `NativeDictionaryPopupView`): a selection in
// the results document closes every popup and opens the first one over the
// results (`handleTextSelection`, `closePopups`); a selection inside a popup
// closes that popup's children and opens a child. The results document itself
// keeps its inline link and query history in the script and shows no chevrons.
// A popup's action bar follows `popupActionBar` alone, history does not force
// it. A new search, a tap in the results that hits no word and closing the
// last popup return to the unchanged results.
//
// Not ported: the swipe back/forward gesture, `initialQuery`/`shouldFocus` (the Linux app has
// no `hoshi://` open route) and the dictionary entry shortcuts (no global
// shortcut manager outside the reader).

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtWebChannel
import QtWebEngine
import Niratan

Item {
    id: page

    // Room the window asks for at the leading edge, where its sidebar toggle
    // floats while the main sidebar is collapsed.
    property real toolbarInset: 0

    // The popup stack over the results, first popup first. Each entry owns its
    // popup model, its mining model and the anchor the selection mapped to
    // page coordinates.
    ListModel {
        id: popups
        dynamicRoles: true
    }
    // The mining model whose command ran last drives the toast.
    property var toastMining: mining

    // Keeps the first position + 1 popups; -1 closes them all.
    function closePopupsAbove(position) {
        const first = position + 1
        if (popups.count <= first)
            return false
        const models = []
        for (let i = first; i < popups.count; ++i) {
            const entry = popups.get(i)
            models.push(entry.entryModel, entry.entryMining)
        }
        if (models.includes(page.toastMining))
            page.toastMining = mining
        popups.remove(first, popups.count - first)
        Qt.callLater(() => models.forEach(entry => entry.destroy()))
        return true
    }

    // The popup at `position` closes with its children; its parent, the
    // results for the first popup, forgets its selection.
    function closePopup(position) {
        page.closePopupsAbove(position - 1)
        if (position === 0)
            view.runJavaScript("window.hoshiSelection?.clearSelection()")
        else
            (popupSurfaces.itemAt(position - 1) as ReaderLookupSurface).clearDocumentSelection()
    }

    // A selection inside the popup at `position` (-1 for the results): the
    // popups above it close first, and a lookup without results adds none.
    function openPopup(position, text, sentence, anchor) {
        page.closePopupsAbove(position)
        const popupModel = popupModelComponent.createObject(page) as DictionaryPopupModel
        popupModel.lookup(text)
        if (!popupModel.hasResults) {
            popupModel.destroy()
            return
        }
        const popupMining = miningComponent.createObject(page) as MiningViewModel
        popupMining.setContext(sentence, "", "", "")
        popups.append({ "entryModel": popupModel, "entryMining": popupMining,
                        "entryAnchor": anchor })
    }

    Component {
        id: popupModelComponent

        DictionaryPopupModel {
            dark: Theme.dark
            background: Theme.popupBackground
            textColor: Theme.popupText
        }
    }

    Component {
        id: miningComponent

        MiningViewModel {
        }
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

        // DictionarySearchView.handleTextSelection: the popups sit over the
        // results, so a selection in the results starts a new stack.
        function textSelected(data: var): void {
            const rect = data.rect
            const origin = view.mapToItem(page, rect.x, rect.y)
            page.openPopup(-1, String(data.text), String(data.sentence),
                           Qt.rect(origin.x, origin.y, rect.width, rect.height))
        }

        function popupTapped(): void {
            if (page.closePopupsAbove(-1))
                view.runJavaScript("window.hoshiSelection?.clearSelection()")
        }
    }

    SearchBar {
        id: searchBar

        objectName: "searchBar"
        x: page.toolbarInset
        y: Theme.spacingSm
        width: page.width - page.toolbarInset
        onSubmitted: {
            page.closePopupsAbove(-1)
            model.lookup(searchBar.text)
        }
    }

    Item {
        id: resultsArea

        x: 0
        y: searchBar.y + searchBar.height
        width: page.width
        height: Math.max(0, page.height - y)

        WebEngineView {
            id: view

            objectName: "results"
            property bool loadingPopupDocument: false
            // A new document must not consume outstanding replies for the old one.
            property int lastMiningRequest: 0
            anchors.fill: parent
            visible: model.hasResults
            backgroundColor: Theme.windowBackground

            webChannel: WebChannel {
                registeredObjects: [dictionaryBridge]
            }
            onNavigationRequested: function(request) {
                const popupDocument = view.loadingPopupDocument && request.isMainFrame
                    && PopupDocuments.isDocument(view, request.url)
                if (popupDocument)
                    view.loadingPopupDocument = false
                else if (request.url.toString() !== "about:blank")
                    request.reject()
            }
            onLoadingChanged: function(loadRequest) {
                if (loadRequest.status === WebEngineView.LoadSucceededStatus && view.visible) {
                    view.runJavaScript("window.hoshiMiningRequestBase = " + lastMiningRequest
                        + "; window.hoshiMiningOptions = " + JSON.stringify(mining.popupMiningOptions())
                        + ";\n" + model.bridgeScript)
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
                    view.loadingPopupDocument = true
                    view.url = PopupDocuments.publish(view, model.html)
                }
            }

        }
    }

    Repeater {
        id: popupSurfaces

        model: popups

        ReaderLookupSurface {
            id: popupSurface

            required property var entryModel
            required property var entryMining
            required property var entryAnchor
            required property int index

            objectName: "dictionaryLookupSurface"
            child: popupSurface.index > 0
            vertical: false
            fullWidth: false
            historyShowsActionBar: false
            z: 1 + popupSurface.index
            popupModel: entryModel
            miningModel: entryMining
            selectionAnchor: entryAnchor
            Component.onCompleted: showResults(popupModel.html)
            onDismissRequested: page.closePopup(popupSurface.index)
            onChildLookupRequested: (text, sentence, anchor) =>
                page.openPopup(popupSurface.index, text, sentence, anchor)
            onTapped: {
                if (page.closePopupsAbove(popupSurface.index))
                    popupSurface.clearDocumentSelection()
            }
            onCommandIssued: page.toastMining = popupSurface.entryMining

            Connections {
                target: popupSurface.popupModel

                function onHtmlChanged() {
                    if (popupSurface.popupModel.hasResults)
                        popupSurface.showResults(popupSurface.popupModel.html)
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
