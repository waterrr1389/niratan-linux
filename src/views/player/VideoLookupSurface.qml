// SPDX-License-Identifier: GPL-3.0-or-later
//
// The video lookup popup surface, following Features/Popup/PopupView.swift
// (popupContent, the action bar, onTapOutside and the close gesture), Features/Popup/PopupModels.swift (PopupLayout:
// popupPadding 4, screenBorderPadding 6, showOnRight, showBelow, width,
// height, position), VideoPlayerScreen.swift (popupView: isVertical false,
// isFullWidth false, bottomInset from VideoControlsMetrics and the mining
// context provider) and VideoControlsView.swift (VideoControlsMetrics:
// popupBottomInset 56 floating, 28 compactBottom).
//
// The WebEngineView, the dictionary bridge and the mining connections are
// the reader surface's (src/views/reader/ReaderLookupSurface.qml); only the
// placement differs: width is min(viewportWidth - 12, popupWidth), the space
// is below or above the cue rectangle by 4 px, showBelow is
// spaceBelow >= spaceAbove || spaceBelow >= popupHeight, the height is
// min(max(0, space - 6), popupHeight), x starts at the cue rectangle's left
// edge clamped to the viewport with a 6 px border, and y starts at the cue's
// bottom when shown below (else its top) and is clamped with bottomInset.
// Scale, transparency and action bar come from the reader popup settings
// (Decision D5). There is no swipe to dismiss: the Mac's swipeDismissJs is
// empty, so the gesture does nothing there either.
//
// prepareMining runs before each mine so the page sets the video mining
// context on the mining view model first.
//
// Nested popups follow VideoPlayerScreen.popupView and PopupWebView.
// Coordinator.didReceive: a selection inside the document emits
// childLookupRequested with the text, its sentence and the rectangle mapped
// to the layer; the layer owns the stack. The action bar carries the history
// chevrons before Close and appears for history as well (PopupView.actionBar);
// a tap inside the document that hits no word emits tapped.

pragma ComponentBehavior: Bound

import QtQuick
import QtWebChannel
import QtWebEngine
import Niratan

// PopupView.body: the opaque card of Theme.popupBackground with an 8 px
// radius and a 1 px textPrimary hairline, as the reader's surface draws it.
Rectangle {
    id: surface
    objectName: "videoLookupSurface"

    color: Theme.popupBackground
    radius: Theme.lookupRadius
    border.width: Theme.hairlineWidth
    border.color: Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.2)

    required property DictionaryPopupModel popupModel
    required property MiningViewModel miningModel
    // A child popup of the video lookup stack.
    property bool child: false
    property rect selectionAnchor
    // Floating control bar 56; compact bottom bar 28.
    property real bottomInset: 56
    // Called before the popup's mine command reaches mineEntry.
    property var prepareMining: null

    signal dismissRequested()
    signal childLookupRequested(string text, string sentence, rect anchor)
    signal tapped()
    // A mining command of this popup ran, so the toast follows it.
    signal commandIssued()
    // The popup sent a mine command; its capture owns the model until
    // replyReady (PopupView.mineEntry's task outlives the popup).
    signal mineStarted(int requestId)

    readonly property bool showsActionBar: ReaderViewModel.popupActionBar
        || popupModel.canGoBack || popupModel.canGoForward

    readonly property int gap: 4
    readonly property int borderInset: 6
    readonly property real viewportWidth: surface.parent ? surface.parent.width : 0
    readonly property real viewportHeight: surface.parent ? surface.parent.height : 0
    readonly property real spaceAbove: surface.selectionAnchor.y - surface.gap
    readonly property real spaceBelow: surface.viewportHeight - surface.bottomInset
        - (surface.selectionAnchor.y + surface.selectionAnchor.height) - surface.gap
    readonly property bool showBelow: surface.spaceBelow >= surface.spaceAbove
        || surface.spaceBelow >= ReaderViewModel.popupHeight
    property int lastMiningRequest: 0

    width: Math.max(1, Math.min(surface.viewportWidth - 2 * surface.borderInset,
                                ReaderViewModel.popupWidth))
    height: Math.max(1, Math.min(Math.max(0, (surface.showBelow ? surface.spaceBelow
                                                              : surface.spaceAbove)
                                          - surface.borderInset),
                                 ReaderViewModel.popupHeight))
    x: Math.max(surface.borderInset, Math.min(surface.viewportWidth - surface.width
                                              - surface.borderInset, surface.selectionAnchor.x))
    y: {
        const top = surface.showBelow
            ? surface.selectionAnchor.y + surface.selectionAnchor.height + surface.gap
            : surface.selectionAnchor.y - surface.gap - surface.height
        return Math.max(surface.borderInset,
                        Math.min(surface.viewportHeight - surface.bottomInset
                                 - surface.borderInset - surface.height, top))
    }
    // PopupView.body: an opaque card in both popupDisableTransparency states,
    // as on the reader. The web view does not take an item opacity, so a
    // translucent frame would only tint the ring around it.
    opacity: 1.0

    // A closed popup keeps no document.
    function clearResults(): void {
        results.loadingPopupDocument = false
        results.url = "about:blank"
    }

    // The document forgets its selection when a child closes.
    function clearDocumentSelection(): void {
        results.runJavaScript("window.hoshiSelection?.clearSelection()")
    }

    function showResults(html: string): void {
        results.loadingPopupDocument = true
        results.url = PopupDocuments.publish(results, html)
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
            results.runJavaScript("window.hoshiShowAnkiNoteButton?.(" + entryIndex + ", '" + noteId + "');")
        }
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
            surface.lastMiningRequest = Math.max(surface.lastMiningRequest, requestId)
            surface.mineStarted(requestId)
            if (surface.prepareMining)
                surface.prepareMining()
            surface.commandIssued()
            surface.miningModel.mineEntry(requestId, content)
        }

        function duplicateCheck(requestId: int, word: var): void {
            surface.lastMiningRequest = Math.max(surface.lastMiningRequest, requestId)
            surface.commandIssued()
            surface.miningModel.duplicateCheck(requestId, word)
        }

        function openAnkiNote(noteIds: var): void {
            surface.commandIssued()
            surface.miningModel.openAnkiNote(noteIds)
        }

        function miningFeedback(result: var): void {
            surface.commandIssued()
            surface.miningModel.miningFeedback(result)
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

        function textSelected(data: var): void {
            const rect = data.rect
            const origin = results.mapToItem(surface.parent, rect.x, rect.y)
            surface.childLookupRequested(String(data.text), String(data.sentence),
                                         Qt.rect(origin.x, origin.y, rect.width, rect.height))
        }

        function popupTapped(): void {
            surface.tapped()
        }
    }

    // A click on the card's own chrome never reaches the video below it. An
    // item that accepts the press, not a TapHandler: a handler only takes a
    // passive grab, which let the stage toggle playback too.
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
    }

    // PopupView.swift places the action bar outside the scaled results: back
    // and forward at the leading edge, Close at the trailing one.
    Item {
        id: actionBar
        objectName: "lookupActionBar"
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.lookupContentInset
        height: visible ? Math.min(Theme.lookupControlHeight,
                                   Math.max(0, parent.height - Theme.lookupContentInsets)) : 0
        visible: surface.showsActionBar

        LookupControl {
            id: backButton
            objectName: "lookupBackButton"
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            active: surface.popupModel.canGoBack
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Back")
            symbol: "chevron.left"
            onActivated: surface.popupModel.navigateBack()
        }

        LookupControl {
            id: forwardButton
            objectName: "lookupForwardButton"
            anchors.left: backButton.right
            anchors.verticalCenter: parent.verticalCenter
            active: surface.popupModel.canGoForward
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Forward")
            symbol: "chevron.right"
            onActivated: surface.popupModel.navigateForward()
        }

        LookupControl {
            objectName: "lookupCloseButton"
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Close lookup")
            symbol: "xmark"
            onActivated: surface.dismissRequested()
        }
    }

    WebEngineView {
        id: results
        property bool loadingPopupDocument: false
        // Inside the rounded border, so the corners and the stroke show.
        // A cramped popup never gives the page a negative size.
        anchors.top: actionBar.bottom
        anchors.left: actionBar.left
        width: Math.max(0, surface.width - Theme.lookupContentInsets)
        height: Math.max(0, surface.height - y - Theme.lookupContentInset)
                - (results.resyncSize ? 1 : 0)
        // Chromium drops a resize the view gets while hidden, and the hidden
        // popup is resized whenever the window or its action bar changes, so
        // the first popup kept a stale page height past the card. A one pixel
        // step on showing hands the page the current size.
        property bool resyncSize: false
        onVisibleChanged: {
            if (!visible)
                return
            results.resyncSize = true
            Qt.callLater(() => results.resyncSize = false)
        }
        backgroundColor: Theme.popupBackground
        property real popupScale: ReaderViewModel.popupScale
        onPopupScaleChanged: runJavaScript("document.documentElement.style.zoom = " + popupScale)

        webChannel: WebChannel {
            registeredObjects: [dictionaryBridge]
        }
        onNavigationRequested: function(request) {
            // The generated shell is the only document that may own the bridge.
            const popupDocument = results.loadingPopupDocument && request.isMainFrame
                && PopupDocuments.isDocument(results, request.url)
            if (popupDocument)
                results.loadingPopupDocument = false
            else if (request.url.toString() !== "about:blank")
                request.reject()
        }
        onLoadingChanged: function(loadRequest) {
            if (loadRequest.status === WebEngineView.LoadSucceededStatus && visible) {
                runJavaScript("document.documentElement.style.zoom = " + popupScale
                    + "; window.hoshiMiningRequestBase = " + surface.lastMiningRequest
                    + "; window.hoshiMiningOptions = " + JSON.stringify(surface.miningModel.popupMiningOptions())
                    + ";\n" + surface.popupModel.bridgeScript)
            }
        }
    }

    AudioSourceMenu {
        popupModel: surface.popupModel
        webView: results
    }
}
