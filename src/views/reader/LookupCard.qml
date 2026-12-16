// SPDX-License-Identifier: GPL-3.0-or-later
//
// The lookup card both lookup surfaces build on: the reader's
// (ReaderLookupSurface.qml) and the video's (player/VideoLookupSurface.qml).
// Follows Features/Popup/PopupView.swift (body's 8 px card with a hairline
// border, popupContent and mineEntry) and PopupWebView.swift
// (Coordinator.userContentController). Each surface adds its own placement
// and header and names the item the results sit under (resultsAnchor).
//
// A selection inside the document (PopupWebView.Coordinator.didReceive) is
// looked up in this same card as one more history step
// (DictionaryPopupModel.lookupSelection), with its own MiningViewModel the
// host creates for the selection's sentence (stepMining) and disposes of when
// the step leaves the history (releaseMining).

pragma ComponentBehavior: Bound

import QtQuick
import QtWebChannel
import Niratan

// PopupView.body: the opaque card of Theme.popupBackground with an 8 px
// radius and a 1 px textPrimary hairline.
Rectangle {
    id: surface

    color: Theme.popupBackground
    radius: Theme.lookupRadius
    border.width: Theme.hairlineWidth
    border.color: Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.2)

    required property DictionaryPopupModel popupModel
    required property MiningViewModel miningModel
    // The item the results sit under, aligned on its left edge.
    required property Item resultsAnchor
    property rect selectionAnchor
    // Creates the MiningViewModel of a nested step for the selection's
    // sentence; releaseMining disposes of one whose step left the history.
    property var stepMining: null
    property var releaseMining: null
    // Runs before each mine command reaches the active mining model.
    property var prepareMine: null
    readonly property bool atRoot: lookupSteps.atRoot
    // The mining model of the step shown now.
    readonly property MiningViewModel activeMining: lookupSteps.activeMining

    // A mining command of this popup ran, so the toast follows it.
    signal commandIssued()

    // PopupView.popupContent's showsActionBar: history shows the bar too, so
    // nested steps can always be navigated.
    readonly property bool showsActionBar: ReaderViewModel.popupActionBar
        || popupModel.canGoBack || popupModel.canGoForward

    // PopupModels.swift, PopupLayout: popupPadding and screenBorderPadding.
    readonly property int gap: 4
    readonly property int borderInset: Theme.lookupBorderInset

    // PopupView.body: an opaque card in both popupDisableTransparency states.
    // The web view does not take an item opacity, so a translucent frame
    // would only tint the ring around it.
    opacity: 1.0

    // A closed popup keeps no document, so a reopened one never shows or
    // answers for its previous lookup while the new document loads.
    function clearResults(): void {
        results.clearDocument()
    }

    function showAnkiNoteButton(entryIndex: int, noteId: string): void {
        results.runJavaScript("window.hoshiShowAnkiNoteButton?.(" + entryIndex + ", '" + noteId + "');")
    }

    function showDocument(html: string): void {
        results.showDocument(html)
    }

    Connections {
        target: surface.popupModel
        function onNavigationRequested(forward) {
            results.runJavaScript(forward ? "window.navigateForward()" : "window.navigateBack()")
        }
    }

    Connections {
        target: surface.miningModel
        function onReplyReady(requestId, payload) {
            dictionaryBridge.replyReady(requestId, payload)
        }
        function onAnkiNoteButtonRequested(entryIndex, noteId) {
            if (surface.atRoot)
                surface.showAnkiNoteButton(entryIndex, noteId)
        }
    }

    LookupSteps {
        id: lookupSteps

        popupModel: surface.popupModel
        rootMining: surface.miningModel
        stepMining: surface.stepMining
        releaseMining: surface.releaseMining
        runJavaScript: script => results.runJavaScript(script)
        onReplyReady: (requestId, payload) => dictionaryBridge.replyReady(requestId, payload)
        onAnkiNoteButtonRequested: (entryIndex, noteId) =>
            surface.showAnkiNoteButton(entryIndex, noteId)
    }

    QtObject {
        id: dictionaryBridge
        objectName: "dictionaryBridge"
        WebChannel.id: "dictionaryBridge"
        signal replyReady(int requestId, var payload)

        function playWordAudio(url: string): void {
            surface.popupModel.playWordAudio(url)
        }

        function showAudioSourceMenu(data: var): void {
            surface.popupModel.showAudioSourceMenu(data)
        }

        function mineEntry(requestId: int, content: var): void {
            results.lastMiningRequest = Math.max(results.lastMiningRequest, requestId)
            if (surface.prepareMine)
                surface.prepareMine(requestId)
            surface.commandIssued()
            surface.activeMining.mineEntry(requestId, content)
        }

        function duplicateCheck(requestId: int, word: var): void {
            results.lastMiningRequest = Math.max(results.lastMiningRequest, requestId)
            surface.commandIssued()
            surface.activeMining.duplicateCheck(requestId, word)
        }

        function openAnkiNote(noteIds: var): void {
            surface.commandIssued()
            surface.activeMining.openAnkiNote(noteIds)
        }

        function miningFeedback(result: var): void {
            surface.commandIssued()
            surface.activeMining.miningFeedback(result)
        }

        // PopupWebView.Coordinator's inline lookup handlers.
        function getEntries(requestId: int, data: var): void {
            dictionaryBridge.replyReady(requestId,
                                        surface.popupModel.getEntries(data.start, data.count))
        }

        function lookupRedirect(requestId: int, query: var): void {
            dictionaryBridge.replyReady(requestId, surface.popupModel.lookupRedirect(String(query)))
        }

        function queryTextSelected(requestId: int, data: var): void {
            dictionaryBridge.replyReady(requestId,
                                        surface.popupModel.queryTextSelected(String(data.text)))
        }

        // PopupWebView.Coordinator.didReceive: looked up in this card.
        function textSelected(data: var): void {
            lookupSteps.select(String(data.text), String(data.sentence))
        }
    }

    // Input on the card's own chrome never reaches what lies beneath it (the
    // page, whose wheel would turn the chapter, or the video, whose click
    // would toggle playback); the controls and the results lie above and keep
    // their own.
    InputShield {}

    DictionaryWebView {
        id: results
        // Inside the rounded border, so the corners and the stroke show.
        // A cramped popup never gives the page a negative size.
        anchors.top: surface.resultsAnchor.bottom
        anchors.left: surface.resultsAnchor.left
        width: Math.max(0, surface.width - Theme.lookupContentInsets)
        height: Math.max(0, surface.height - y - Theme.lookupContentInset) - results.heightStep
        backgroundColor: Theme.popupBackground
        bridge: dictionaryBridge
        popupModel: surface.popupModel
        miningModel: surface.miningModel
        popupScale: ReaderViewModel.popupScale
    }

    AudioSourceMenu {
        popupModel: surface.popupModel
        webView: results
    }
}
