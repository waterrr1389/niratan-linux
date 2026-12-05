// SPDX-License-Identifier: GPL-3.0-or-later
//
// Follows Features/Popup/PopupView.swift (body's 8 px card with a hairline
// border, popupContent, actionBar, sasayakiControls, mineEntry's sasayakiCue
// and the wasPaused/onPause/onSasayakiJumpDismiss wiring),
// Core/AnkiManager.swift (needsSasayakiAudio), PopupWebView.swift
// (Coordinator.userContentController, updateUIView) and
// NativeMac/NativeReaderView.swift (handleSelection's cue and auto-pause,
// closePopup(resumePausedPlayback:)).
//
// A selection inside the popup's document (PopupWebView.Coordinator.
// didReceive) is looked up in this same card as one more history step
// (DictionaryPopupModel.lookupSelection); the card keeps its place, size and
// controls. This is an owner decision that departs from
// PopupPresentationCoordinator.present, which opens a child popup on top.
// Each nested step mines as that child does: with its own MiningViewModel,
// which the host creates for the selection's sentence (stepMining), and
// without a Sasayaki cue, and only the root lookup pauses or resumes
// playback. The Sasayaki controls of the root lookup's cue stay at every
// step under the root's rule (a cue and audio), so the bar keeps its shape
// while navigating; this is an owner decision beyond Swift, whose child popup
// has no cue and no controls. activeMining is the model of the step shown
// now. The action bar holds back and forward
// chevrons before Close (PopupView.actionBar), enabled by the popup model's
// history counts.
//
// Deliberate Linux differences: the card is the solid PLAN.md surface in both
// popupDisableTransparency states (the setting keeps its stored value but the
// popup is never translucent), and the Sasayaki jump control draws forward.fill
// because the Phosphor set bundled here has no forward.frame glyph. The
// Sasayaki row keeps clear of the chevrons and Close instead of overlapping
// them. There is no swipe to dismiss: the Mac's swipeDismissJs is empty, so
// the gesture does nothing there either.

pragma ComponentBehavior: Bound

import QtQuick
import QtWebChannel
import Niratan

// PopupView.body: the opaque card of Theme.popupBackground with an 8 px
// radius and a 1 px textPrimary hairline; PopupView.actionBar and
// sasayakiControls(for:includesActionBar:) share one top row above the
// results, each control a 52x32 hit area.
Rectangle {
    id: surface

    color: Theme.popupBackground
    radius: Theme.lookupRadius
    border.width: Theme.hairlineWidth
    border.color: Qt.rgba(Theme.textPrimary.r, Theme.textPrimary.g, Theme.textPrimary.b, 0.2)
    clip: true

    required property DictionaryPopupModel popupModel
    required property MiningViewModel miningModel
    // Absent on the dictionary page, which has no audiobook.
    property SasayakiViewModel player: null
    // Creates the MiningViewModel of a nested step for the selection's
    // sentence; releaseMining disposes of one whose step left the history.
    property var stepMining: null
    property var releaseMining: null
    property rect selectionAnchor
    // The cue captured at selection time and the pause this lookup recorded
    // (NativeReaderPopup.sasayakiCue and NativeReaderModel.wasPaused).
    property var popupCue: ({})
    property bool wasPaused: false
    readonly property bool atRoot: lookupSteps.atRoot
    // The mining model of the step shown now.
    readonly property MiningViewModel activeMining: lookupSteps.activeMining
    // The root lookup's cue, which the controls play at every step.
    readonly property bool hasPopupCue: visible && popupCue.id !== undefined
    // PopupView.popupContent's showsActionBar, on the dictionary page too: an
    // owner decision departing from NativeDictionaryPopupView, whose bar
    // follows popupActionBar alone, so nested steps can always be navigated.
    readonly property bool showsActionBar: ReaderViewModel.popupActionBar
        || popupModel.canGoBack || popupModel.canGoForward
    readonly property bool showsSasayakiControls: hasPopupCue && player !== null && player.hasAudio
    readonly property bool showsControls: showsActionBar || showsSasayakiControls
    readonly property bool cuePlaying: player !== null && (player.playing || wasPaused)
    signal dismissRequested(bool resumePausedPlayback)
    // A mining command of this popup ran, so the page toast follows it.
    signal commandIssued()

    // PopupModels.swift: PopupLayout positions the surface in reader coordinates.
    readonly property int gap: 4
    readonly property int borderInset: 6
    readonly property real leftSpace: selectionAnchor.x - gap
    readonly property real anchorRight: selectionAnchor.x + selectionAnchor.width
    readonly property real anchorBottom: selectionAnchor.y + selectionAnchor.height
    readonly property real rightSpace: parent.width - anchorRight - gap
    readonly property real aboveSpace: selectionAnchor.y - gap
    readonly property real belowSpace: parent.height - anchorBottom - gap
    readonly property bool placeRight: rightSpace >= leftSpace || rightSpace >= ReaderViewModel.popupWidth
    readonly property bool placeBelow: belowSpace >= aboveSpace || belowSpace >= ReaderViewModel.popupHeight
    property bool fullWidth: ReaderViewModel.popupFullWidth
    property bool vertical: ReaderViewModel.verticalWriting
    readonly property real insetWidth: parent.width - 2 * borderInset
    readonly property real insetHeight: parent.height - 2 * borderInset

    function showResults(html: string): void {
        // NativeReaderView.handleSelection pauses only once results exist.
        if (player !== null && player.playing)
            wasPaused = player.pauseForLookup()
        results.showDocument(html)
    }

    // NativeReaderView.handleSelection: the selection's offset picks the cue of
    // the reader's current chapter before the popup is built.
    function captureCue(): void {
        popupCue = ReaderViewModel.lookupOffset >= 0
            ? player.findPopupCue(ReaderViewModel.chapterIndex, ReaderViewModel.lookupOffset)
            : ({})
    }

    // NativeReaderView.closePopup(resumePausedPlayback:): only a recorded pause
    // resumes, and every close forgets it.
    function dismiss(resumePausedPlayback: bool): void {
        const recorded = wasPaused
        wasPaused = false
        if (resumePausedPlayback && player !== null)
            player.resumeAfterLookup(recorded)
    }

    // A closed popup keeps no document, so a reopened one never shows or
    // answers for its previous lookup while the new document loads.
    function clearResults(): void {
        results.clearDocument()
    }

    function showAnkiNoteButton(entryIndex: int, noteId: string): void {
        results.runJavaScript("window.hoshiShowAnkiNoteButton?.(" + entryIndex + ", '" + noteId + "');")
    }

    // The header control clears the remembered pause before toggling.
    function togglePlayback(): void {
        wasPaused = false
        player.togglePlayback()
    }

    // PopupView.sasayakiControls: all three stop word audio first.
    function replayCue(): void {
        if (!hasPopupCue)
            return
        surface.popupModel.stopWordAudio()
        player.playCue(popupCue.id, true)
    }

    function toggleCuePlayback(): void {
        if (!hasPopupCue)
            return
        surface.popupModel.stopWordAudio()
        if (wasPaused)
            wasPaused = false
        else
            player.togglePlayback()
    }

    // NativeReaderView.onSasayakiJumpDismiss and jumpToSasayakiCue: sync the
    // bookmark at the cue's reader progress, play without a stop, and close
    // without resuming.
    function jumpToCue(): void {
        if (!hasPopupCue)
            return
        const cue = popupCue
        surface.popupModel.stopWordAudio()
        if (cue.chapterIndex !== ReaderViewModel.chapterIndex)
            player.prepareTransition()
        ReaderViewModel.syncBookmarkToProgress(cue.chapterIndex, cue.progress)
        player.playCue(cue.id, false)
        surface.dismissRequested(false)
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
        function onSasayakiAudioRequested(cueId, sentence, format, bitrate) {
            surface.player.requestCueAudio(cueId, sentence, format, bitrate)
        }
    }

    Connections {
        target: surface.popupModel
        function onNavigationRequested(forward) {
            results.runJavaScript(forward ? "window.navigateForward()" : "window.navigateBack()")
        }
    }

    Connections {
        target: surface.player
        function onCueAudioReady(data) {
            surface.miningModel.sasayakiAudioReady(data,
                                                   ReaderViewModel.installSasayakiAudio(data))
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
            // PopupView.mineEntry: the selection's cue goes with the mine, and
            // an empty id means this step has no cue audio.
            const mining = surface.activeMining
            mining.setSasayakiCue(surface.atRoot && surface.popupCue.id !== undefined
                                  ? surface.popupCue.id : "")
            surface.commandIssued()
            mining.mineEntry(requestId, content)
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

    width: Math.max(1, fullWidth ? insetWidth : Math.min(ReaderViewModel.popupWidth, vertical
                    ? Math.min(parent.width, Math.max(leftSpace, rightSpace) - borderInset) : insetWidth))
    height: Math.max(1, Math.min(ReaderViewModel.popupHeight, insetHeight,
                     vertical || fullWidth ? insetHeight : (placeBelow ? belowSpace : aboveSpace) - borderInset))
    x: fullWidth ? Math.max(0, (parent.width - width) / 2)
       : vertical ? Math.max(0, Math.min(parent.width - width, placeRight
                             ? anchorRight + gap : selectionAnchor.x - gap - width))
       : Math.max(0, Math.min(parent.width - width, Math.max(borderInset,
                             Math.min(parent.width - width - borderInset, selectionAnchor.x))))
    y: Math.max(0, Math.min(parent.height - height, Math.max(borderInset,
                Math.min(parent.height - height - borderInset, fullWidth
                         ? parent.height : vertical ? selectionAnchor.y : placeBelow
                         ? anchorBottom + gap : selectionAnchor.y - gap - height))))
    // PopupView.body: an opaque card in both popupDisableTransparency states.
    opacity: 1.0

    // Input on the card's own chrome never reaches the page under it; the
    // controls and the results lie above and keep their own. The results
    // scroll themselves, so a wheel over the border or the action bar must
    // not turn the chapter behind the card.
    InputShield {}

    // PopupView.actionBar and sasayakiControls(for:includesActionBar:): one
    // row above the results; the Sasayaki controls replace the bar and share
    // its row with the chevrons and Close when the action bar is on.
    Item {
        id: controlsRow

        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.lookupContentInset
        height: surface.showsControls
                ? Math.min(Theme.lookupControlBarHeight,
                           Math.max(0, surface.height - Theme.lookupContentInsets))
                : 0

        // Swift's ZStack centres the Sasayaki row over the action bar, which
        // at 320 px puts Jump over Close's leading edge. Here the row keeps
        // Close's slot free on both sides and narrows its spacing to fit; in
        // a popup too narrow even for that, every control narrows so all of
        // them stay whole and none overlaps another.
        readonly property int controlCount: (surface.showsSasayakiControls ? 3 : 0)
                                            + (surface.showsActionBar ? 3 : 0)
        readonly property real closeInset: surface.showsActionBar ? Theme.lookupCloseInset : 0
        // One device-independent pixel stays free beside the Sasayaki row so
        // rounding never lets neighbouring hit areas overlap.
        readonly property real controlWidth:
            Math.min(Theme.lookupControlWidth,
                     Math.max(0, (width - closeInset - 2) / Math.max(1, controlCount)))
        readonly property real closeReserve: surface.showsActionBar ? controlWidth + closeInset : 0
        // Back and forward sit at the leading edge, Close at the trailing one.
        readonly property real chevronReserve: surface.showsActionBar ? 2 * controlWidth : 0
        readonly property real middleWidth: width - chevronReserve - closeReserve

        Item {
            id: actionBar
            objectName: "lookupActionBar"
            anchors.fill: parent
            visible: surface.showsActionBar

            LookupControl {
                id: backButton
                objectName: "lookupBackButton"
                width: controlsRow.controlWidth
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                active: surface.popupModel.canGoBack
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Back")
                Accessible.onPressAction: surface.popupModel.navigateBack()
                symbol: "chevron.left"
                onActivated: surface.popupModel.navigateBack()
            }

            LookupControl {
                id: forwardButton
                objectName: "lookupForwardButton"
                width: controlsRow.controlWidth
                anchors.left: backButton.right
                anchors.verticalCenter: parent.verticalCenter
                active: surface.popupModel.canGoForward
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Forward")
                Accessible.onPressAction: surface.popupModel.navigateForward()
                symbol: "chevron.right"
                onActivated: surface.popupModel.navigateForward()
            }

            LookupControl {
                id: closeButton
                objectName: "lookupCloseButton"
                width: controlsRow.controlWidth
                anchors.right: parent.right
                anchors.rightMargin: Theme.lookupCloseInset
                anchors.verticalCenter: parent.verticalCenter
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Close lookup")
                Accessible.onPressAction: surface.dismissRequested(true)
                symbol: "xmark"
                onActivated: surface.dismissRequested(true)
            }
        }

        Item {
            id: sasayakiControls
            objectName: "lookupSasayakiControls"
            anchors.fill: parent
            visible: surface.showsSasayakiControls

            Row {
                anchors.verticalCenter: parent.verticalCenter
                x: controlsRow.chevronReserve + Math.max(0, (controlsRow.middleWidth - width) / 2)
                spacing: Math.max(0, Math.min(Theme.lookupControlSpacing,
                                              (controlsRow.middleWidth
                                               - 3 * controlsRow.controlWidth) / 2))

                LookupControl {
                    objectName: "lookupSasayakiReplay"
                    width: controlsRow.controlWidth
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Replay cue")
                    Accessible.onPressAction: surface.replayCue()
                    symbol: "arrow.clockwise"
                    onActivated: surface.replayCue()
                }

                LookupControl {
                    objectName: "lookupSasayakiPlayback"
                    width: controlsRow.controlWidth
                    Accessible.role: Accessible.Button
                    Accessible.name: surface.cuePlaying
                                     ? qsTr("Pause Sasayaki") : qsTr("Play Sasayaki")
                    Accessible.onPressAction: surface.toggleCuePlayback()
                    symbol: surface.cuePlaying ? "pause.fill" : "play.fill"
                    onActivated: surface.toggleCuePlayback()
                }

                LookupControl {
                    objectName: "lookupSasayakiJump"
                    width: controlsRow.controlWidth
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Jump to cue")
                    Accessible.onPressAction: surface.jumpToCue()
                    symbol: "forward.fill"
                    onActivated: surface.jumpToCue()
                }
            }
        }
    }

    Rectangle {
        id: controlsDivider

        anchors.top: controlsRow.bottom
        anchors.left: controlsRow.left
        anchors.right: controlsRow.right
        height: surface.showsControls ? Theme.hairlineWidth : 0
        visible: surface.showsControls
        color: Theme.separator
    }

    DictionaryWebView {
        id: results
        // Inside the rounded border, so the corners and the stroke show.
        // A cramped popup never gives the page a negative size.
        anchors.top: controlsDivider.bottom
        anchors.left: controlsRow.left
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
