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
// The web view is the shared DictionaryWebView; the dictionary bridge and the
// mining connections are the reader surface's (src/views/reader/ReaderLookupSurface.qml); only the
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
// context on the mining view model of the step shown (activeMining) first.
//
// A selection inside the document (PopupWebView.Coordinator.didReceive) is
// looked up in this same card as one more history step
// (DictionaryPopupModel.lookupSelection); the card keeps its place. This is an
// owner decision that departs from PopupPresentationCoordinator.present,
// which opens a child popup on top. Each nested step mines as that child does,
// with its own MiningViewModel the layer creates for the selection's sentence
// (stepMining) and disposes of when the step leaves the history
// (releaseMining). The action bar carries the history chevrons before Close
// and appears for history as well (PopupView.actionBar).

pragma ComponentBehavior: Bound

import QtQuick
import QtWebChannel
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
    property rect selectionAnchor
    // Floating control bar 56; compact bottom bar 28.
    property real bottomInset: 56
    // Called before the popup's mine command reaches mineEntry.
    property var prepareMining: null
    // Creates the MiningViewModel of a nested step for the selection's
    // sentence; releaseMining disposes of one whose step left the history.
    property var stepMining: null
    property var releaseMining: null
    readonly property bool atRoot: lookupSteps.atRoot
    // The mining model of the step shown now.
    readonly property MiningViewModel activeMining: lookupSteps.activeMining

    signal dismissRequested()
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
        results.clearDocument()
    }

    function showAnkiNoteButton(entryIndex: int, noteId: string): void {
        results.runJavaScript("window.hoshiShowAnkiNoteButton?.(" + entryIndex + ", '" + noteId + "');")
    }

    function showResults(html: string): void {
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
            surface.mineStarted(requestId)
            if (surface.prepareMining)
                surface.prepareMining()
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

    // Input on the card's own chrome never reaches the video below it, which
    // would toggle playback; the controls and the results lie above.
    InputShield {}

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

    DictionaryWebView {
        id: results
        // Inside the rounded border, so the corners and the stroke show.
        // A cramped popup never gives the page a negative size.
        anchors.top: actionBar.bottom
        anchors.left: actionBar.left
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
