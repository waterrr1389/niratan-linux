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
// The host controls `shown`. The card waits unseen until its entries are drawn,
// then grows out of the looked-up word while it fades in, and closes the same way
// back. Input, reservations and the document token end at close; the old
// document stays visible through the exit. Every new word enters afresh, also
// during the close or while the card is open for another. A nested step (Back,
// Forward, a selection in the card) swaps the results in place, without motion.
//
// What keeps the text still:
// - The card is on one layer while it is visible; leaving the layer would
//   redraw every edge.
// - The layer is sampled smoothly while it is scaled. The default picks the
//   nearest pixel, and each stroke then jumps by up to a pixel on its own.
// - The card covers whole device pixels (snapped), so the settled text is as
//   sharp as text drawn directly.
// - One spring moves the scale and the opacity, so little travel is left once
//   the text is readable.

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
    // The item the results sit under, a child of the card; without height the
    // results start at the card's top.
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

    // 0 hidden, 1 shown; owned by its spring.
    property real reveal
    // Whether the card is to be seen; a shown card waits for its entries first.
    property bool entered: false
    readonly property bool animating: (shown && !entered) || spring.running
    // The closed card's document waits for the exit to end.
    property bool clearPending: false
    property bool created: false
    // Whether the page still holds the document that a lookup replaced.
    property bool stale: false

    Spring on reveal {
        id: spring
        to: surface.entered ? 1 : 0
        preset: Spring.Snappy
    }

    // A page that never reports its entries still gets its card.
    Timer {
        id: paintLimit
        interval: Theme.lookupPaintLimit
        onTriggered: surface.entered = surface.shown
    }

    visible: shown || animating
    enabled: shown
    opacity: Math.max(Theme.webViewLeastOpacity, Math.min(1, surface.reveal))
    layer.enabled: visible
    layer.smooth: spring.running

    // The card grows from, and shrinks to, its point nearest the selection.
    transform: Scale {
        readonly property real factor: Theme.popupEnterScale
            + (1 - Theme.popupEnterScale) * surface.reveal

        origin.x: Math.max(0, Math.min(surface.width, surface.selectionAnchor.x
                                       + surface.selectionAnchor.width / 2 - surface.x))
        origin.y: Math.max(0, Math.min(surface.height, surface.selectionAnchor.y
                                       + surface.selectionAnchor.height / 2 - surface.y))
        xScale: factor
        yScale: factor
    }

    // `value`, a position in the parent or a length, on a device pixel. Qt draws
    // a layer one pixel too wide, stretching all in it, unless its item's own
    // position times the pixel ratio is a whole number to the last digit, so a
    // pixel that does not survive the division is passed over.
    function snapped(value: real): real {
        const ratio = surface.pixelRatio
        const nearest = Math.round(value * ratio)
        for (let pixel = nearest; pixel < nearest + 8; ++pixel) {
            if (pixel / ratio * ratio === pixel)
                return pixel / ratio
        }
        return nearest / ratio
    }

    // A lookup during the exit or over an open card starts hidden.
    function enter(): void {
        surface.entered = false
        spring.snap()
        paintLimit.restart()
    }

    onShownChanged: {
        // The host's binding settling while the card is created is no
        // opening or closing.
        if (!surface.created)
            return
        if (shown) {
            surface.enter()
        } else {
            paintLimit.stop()
            surface.entered = false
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
        // just closed still shows, though its exit may not have started.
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
        if (surface.shown)
            surface.enter()
        surface.stale = true
        results.showDocument(html)
    }

    Connections {
        target: surface.popupModel
        function onNavigationRequested(forward) {
            results.runJavaScript(forward ? "window.navigateForward()" : "window.navigateBack()")
        }
        function onAudioErrorChanged() {
            if (surface.popupModel.audioError !== "")
                audioErrorHold.restart()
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

        // A replaced document's report is ignored.
        function entriesPainted(documentToken: int): void {
            if (surface.shown && documentToken === surface.documentToken)
                surface.entered = true
        }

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

    RoundedBody {
        id: body

        // The top edge clips the results as the bottom one does unless a
        // control row lies between.
        readonly property bool underControls: surface.resultsAnchor.height > 0

        anchors.fill: parent
        anchors.leftMargin: surface.border.width
        anchors.rightMargin: surface.border.width
        anchors.bottomMargin: clipInset
        radius: surface.radius
        contentInset: Theme.lookupTextInset
        roundedTop: !underControls

        DictionaryWebView {
            id: results

            y: body.underControls ? surface.resultsAnchor.y + surface.resultsAnchor.height
                                  : body.clipInset
            width: body.width
            // A cramped popup never gives the page a negative size.
            height: Math.max(0, body.height - y) - results.heightStep
            // The page reaches into the rounded corners, which only the card
            // paints.
            backgroundColor: "transparent"
            bridge: dictionaryBridge
            popupModel: surface.popupModel
            miningModel: surface.miningModel
            popupScale: ReaderViewModel.popupScale
            opacity: surface.stale ? Theme.webViewLeastOpacity : 1
        }
    }

    AudioErrorLabel {
        anchors.bottomMargin: surface.border.width
        surfaceColor: Theme.popupBackground
        text: surface.popupModel.audioError
        visible: audioErrorHold.running && text !== ""
    }

    Timer {
        id: audioErrorHold

        interval: 4000
    }

    // The base DictionaryWebView hands the loaded document is its token.
    Connections {
        target: results
        function onLoadingChanged(loadRequest) {
            if (loadRequest.status === WebEngineView.LoadSucceededStatus
                    && loadRequest.url.toString() !== "about:blank") {
                surface.documentToken = results.lastMiningRequest
                surface.stale = false
            }
        }
    }

    AudioSourceMenu {
        popupModel: surface.popupModel
        webView: results
    }
}
