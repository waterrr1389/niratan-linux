// SPDX-License-Identifier: GPL-3.0-or-later
//
// The lookup card both the reader's and the video's lookup surfaces build on.
// Each surface adds its own placement and header and names the item the results
// sit under (resultsAnchor).
//
// A selection inside the document is looked up in this same card (LookupSteps).
// A mine binds to the step shown when it starts (reserveMine), before its word
// audio loads, so a selection or Back meanwhile does not move it; the reservation
// outlives the step.
//
// The host controls `shown`. Video fades at full size to keep text still.
// Other cards spring in and out. Input, reservations and the document token
// end at close. The old document stays visible through the fade.
// A lookup during the close
// enters afresh with its own content; one while the card is open and settled
// swaps the document in place. A nested step (Back, Forward, a selection in the
// card) swaps the results without motion: the document paints the new entries
// after QML learns of the step, and nothing tells QML when that paint lands, so a
// nudge started here would move and fade the old entries and let the new ones pop
// in mid-motion.

pragma ComponentBehavior: Bound

import QtQuick
import QtWebChannel
import QtWebEngine
import Niratan

ContinuousRectangle {
    id: surface

    color: Theme.popupBackground
    radius: Theme.lookupRadius
    border.width: Theme.hairlineWidth
    border.color: Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.2)

    // Whether the host shows the card; visibility follows it with the exit.
    // Like `visible`, it holds unless the host says otherwise.
    property bool shown: true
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

    // Reservation tokens of the mines whose content is still being prepared,
    // by request id (MiningViewModel.reserveMine).
    property var reservedMines: ({})
    // The request base the shown document received, which its bridge sends
    // with each reservation; -1 while no document is loaded. Every document
    // gets a new base, so a replaced one cannot reserve in the new one.
    property int documentToken: -1
    // The last mining request id; a rebuilt card continues from its host's.
    property alias lastMiningRequest: results.lastMiningRequest

    // A mining command of this popup ran, so the toast follows it.
    signal commandIssued()
    // The closing card's exit ended; it is no longer visible.
    signal exitFinished()

    // History shows the bar too, so nested steps can always be navigated.
    readonly property bool showsActionBar: ReaderViewModel.popupActionBar
        || popupModel.canGoBack || popupModel.canGoForward

    readonly property int gap: 4
    readonly property int borderInset: Theme.lookupBorderInset

    property bool videoMotion: false
    property real springReveal
    property real fadeReveal
    readonly property real reveal: videoMotion ? fadeReveal : springReveal
    property real pop
    readonly property bool animating: revealSpring.running || popSpring.running || fade.running
    // The closed card's document waits for the exit to end.
    property bool clearPending: false
    property bool created: false

    Spring on springReveal {
        id: revealSpring
        to: surface.shown && !surface.videoMotion ? 1 : 0
        preset: surface.shown ? Spring.Bouncy : Spring.Snappy
    }

    NumberAnimation {
        id: fade
        target: surface
        property: "fadeReveal"
        duration: surface.shown ? Theme.videoLookupFadeIn : Theme.videoLookupFadeOut
        easing.type: Theme.easingStandard
    }

    Spring on pop {
        id: popSpring
        to: surface.shown || surface.videoMotion ? 1 : Theme.lookupExitScale
        preset: surface.shown ? Spring.Bouncy : Spring.Snappy
    }

    visible: shown || animating
    enabled: shown
    // Keep the web view and border on the same layer through the last video
    // fade frame and subsequent reading, until the card is hidden.
    opacity: Math.max(Theme.webViewLeastOpacity, Math.min(1, reveal))
    layer.enabled: videoMotion ? visible : animating

    // The card grows from, and shrinks toward, its point nearest the
    // selection anchor (in the parent's coordinates).
    transform: Scale {
        origin.x: Math.max(0, Math.min(surface.width, surface.selectionAnchor.x
                                       + surface.selectionAnchor.width / 2 - surface.x))
        origin.y: Math.max(0, Math.min(surface.height, surface.selectionAnchor.y
                                       + surface.selectionAnchor.height / 2 - surface.y))
        xScale: surface.pop
        yScale: surface.pop
    }

    // A lookup during the exit starts with the new document hidden.
    function enter(): void {
        if (surface.videoMotion) {
            fade.stop()
            surface.fadeReveal = 0
            fade.to = 1
            fade.start()
            return
        }
        revealSpring.reset(0)
        popSpring.reset(Theme.lookupEnterScale)
    }

    onShownChanged: {
        // The host's binding settling while the card is created is no
        // opening or closing.
        if (!surface.created)
            return
        if (shown) {
            surface.enter()
        } else {
            if (surface.videoMotion) {
                fade.stop()
                fade.to = 0
                fade.start()
            }
            surface.clearResults()
        }
    }

    onAnimatingChanged: {
        if (animating || shown)
            return
        surface.finishClear()
        surface.exitFinished()
    }

    Component.onCompleted: {
        surface.created = true
        if (shown)
            surface.enter()
    }

    // A closed popup keeps no document, so a reopened one never shows or
    // answers for its previous lookup while the new document loads. The
    // reservations and the token end at once; the document stays on screen
    // until the exit ends, unless a new one replaced it first.
    function clearResults(): void {
        surface.cancelReservations()
        surface.documentToken = -1
        // A card with nothing on screen has nothing to keep. One that has
        // just closed still shows, though its springs may not have started.
        if (!surface.shown && !surface.animating && surface.reveal <= 0) {
            surface.clearPending = false
            results.clearDocument()
            return
        }
        surface.clearPending = true
        // The host's shown binding may change after this call in the same
        // signal, so the exit is looked for once bindings settled.
        Qt.callLater(surface.finishClear)
    }

    function finishClear(): void {
        if (!surface.clearPending || (!surface.shown && surface.animating))
            return
        surface.clearPending = false
        results.clearDocument()
    }

    // The document whose mines are still being prepared is going away, so
    // their content will not come.
    function cancelReservations(): void {
        const reserved = surface.reservedMines
        surface.reservedMines = ({})
        for (const requestId in reserved)
            surface.miningModel.cancelMine(reserved[requestId])
    }

    function showAnkiNoteButton(entryIndex: int, noteId: string): void {
        results.runJavaScript("window.hoshiShowAnkiNoteButton?.(" + entryIndex + ", '" + noteId + "');")
    }

    function showDocument(html: string): void {
        surface.clearPending = false
        surface.cancelReservations()
        surface.documentToken = -1
        results.lastMiningRequest += 1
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

        function rememberRecording(data: var): void {
            surface.popupModel.rememberRecording(data)
        }

        // The mine binds to the step shown now; its content follows under the
        // same request id once the word audio is in. The reservation ends
        // with this bridge, so a card that goes away releases its mines.
        function reserveMine(requestId: int, documentToken: int): void {
            if (documentToken !== surface.documentToken)
                return
            results.lastMiningRequest = Math.max(results.lastMiningRequest, requestId)
            if (surface.prepareMine)
                surface.prepareMine(requestId)
            surface.commandIssued()
            surface.reservedMines[requestId] = surface.activeMining.reserveMine(requestId,
                                                                                dictionaryBridge)
        }

        // The content could not be prepared; the failure goes to the step the
        // mine came from. A replaced document's cancel is ignored.
        function cancelMine(requestId: int, documentToken: int, feedback: var): void {
            const token = surface.reservedMines[requestId]
            if (token === undefined || documentToken !== surface.documentToken)
                return
            delete surface.reservedMines[requestId]
            surface.miningModel.cancelMine(token, feedback)
        }

        // Content for a reservation that was cancelled, or from a replaced
        // document, is ignored.
        function mineReserved(requestId: int, content: var, documentToken: int): void {
            const token = surface.reservedMines[requestId]
            if (token === undefined || documentToken !== surface.documentToken)
                return
            results.lastMiningRequest = Math.max(results.lastMiningRequest, requestId)
            delete surface.reservedMines[requestId]
            surface.miningModel.mineReserved(token, requestId, content)
        }

        // The card's own checks run on every render and after every mine, so
        // they leave the toast with the step whose command ran last.
        function duplicateCheck(requestId: int, word: var): void {
            results.lastMiningRequest = Math.max(results.lastMiningRequest, requestId)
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

    // The base DictionaryWebView hands the loaded document is its token.
    Connections {
        target: results
        function onLoadingChanged(loadRequest) {
            if (loadRequest.status === WebEngineView.LoadSucceededStatus
                    && loadRequest.url.toString() !== "about:blank")
                surface.documentToken = results.lastMiningRequest
        }
    }

    AudioSourceMenu {
        popupModel: surface.popupModel
        webView: results
    }
}
