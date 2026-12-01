// SPDX-License-Identifier: GPL-3.0-or-later
//
// The video lookup layer: the subtitle overlay, the lookup popup surface and
// the wiring between them, following Features/Video/VideoPlayerScreen.swift
// (popupView: the overlay instance, popupView's miningContextProvider,
// areSubtitlesVisible and configureSubtitleRendering),
// Features/Video/VideoLookupCoordinator.swift (present, closeAll,
// resumePlaybackAfterPopupIfNeeded) and
// Features/Video/Playback/PlaybackEngine.swift (VideoPlaybackSource.title).
//
// The layer owns one PlayerLookupViewModel for the root popup and its own
// child-popup stack (VideoPlayerScreen.popupView's onTextSelected and
// VideoLookupCoordinator.dismiss): a selection inside a popup closes that
// popup's children, adds a child with its own DictionaryPopupModel and
// MiningViewModel, and leaves the root and playback alone. Pause and play
// requests pause and resume mpv. The stored videoAutoPauseOnLookup and desktopLookupHoverDelayMs
// settings are pushed on creation and whenever the video settings change.
//
// Text subtitles: a readable external SRT/WebVTT/ASS/SSA document or a
// non-empty extracted embedded SRT becomes the lookup document and turns
// mpv's native rendering off, so the overlay draws it. An empty document, a
// read failure or a cancelled extraction turns native rendering back on
// (image tracks stay with mpv). The subtitle toggle hides the overlay without
// losing the selected track because native rendering stays off while a text
// document is loaded.
//
// A lookup: the overlay's click or Shift-hover calls lookupAt, remembers the
// cue, the anchor rectangle and the highlight result, and the view model
// opens the root popup; a selection inside a popup opens a child through
// openChild. The popup's generated HTML is loaded from the model's
// htmlChanged, and the theme colours are bound to the model. A no-result
// lookup or any close clears the highlight. The mining context is set when
// the popup opens, again when the active cue changes and immediately before
// each mine command, and closing clears it so a later dictionary mine never
// carries video fields. The mining context always carries the active cue: a
// child popup's own selection sentence is not the card's sentence, as
// VideoPlayerScreen.swift's provider ignores it. Each popup's screenshot
// request is routed to the engine and answered through that popup's own mining
// model, which outlives a closed popup until its capture finishes.

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

Item {
    id: lookupLayer

    required property MpvItem engine
    required property MiningViewModel miningModel
    property url videoFile
    // VideoPlayerScreen leaves with its window, popups included. The port
    // keeps the window and clears the clip instead (PlayerPage.unloadVideo),
    // so the popups close then; one kept while hidden came back with a blank
    // web view.
    onVideoFileChanged: {
        if (lookupLayer.videoFile.toString().length === 0)
            lookupLayer.closeLookup()
    }
    property bool paused: false
    property bool shiftPressed: false
    property real bottomInset: 56
    // Space the visible playback bar takes from the bottom of the picture;
    // the subtitle overlay keeps its block above it.
    property real subtitleBottomInset: 0

    readonly property bool hasPopup: playerLookup.hasPopup
    readonly property bool textDocumentLoaded: lookupLayer.externalText || lookupLayer.embeddedText
    // PlayerLookupViewModel's popupModel is a QObject; the surface needs the
    // concrete DictionaryPopupModel it holds.
    readonly property var popupSurfaceModel: playerLookup.popupModel
    property bool externalText: false
    property bool embeddedText: false
    property string highlightedCueId: ""
    property var lookupHighlight: null
    property rect lookupAnchor
    // The mining screenshot mpv is writing, by file URL, so every popup is
    // answered through its own model (VideoPlayerScreen.popupView keeps one
    // miningContextProvider per popup).
    property var pendingScreenshots: ({})
    // Mining models with a mine in flight, by the page's request ids: the
    // command owns its capture until replyReady, as PopupView.mineEntry's task
    // does, not just until the screenshot answer.
    property var liveMinings: []
    // Mining models whose child popup closed while a mine was still in flight;
    // the reply destroys them.
    property var closingMinings: []

    // PopupPresentationCoordinator: the root popup's children, in stacking
    // order. Each entry owns its popup model, its mining model and the anchor
    // the selection mapped to layer coordinates.
    ListModel {
        id: childPopups
        dynamicRoles: true
    }
    // The mining model whose command ran last drives the toast.
    property var toastMining: lookupLayer.miningModel

    function liveMiningEntry(model) {
        for (const entry of lookupLayer.liveMinings) {
            if (entry.model === model)
                return entry
        }
        return null
    }

    // Sends one popup's screenshot request to mpv and remembers its model.
    function requestScreenshot(model, path) {
        const file = lookupLayer.fileUrl(path)
        lookupLayer.pendingScreenshots[file.toString()] = model
        if (!lookupLayer.engine.screenshot(file)) {
            delete lookupLayer.pendingScreenshots[file.toString()]
            model.screenshotFinished(false)
        }
    }

    // Answers the model whose capture asked for this file. The request is
    // answered when mpv has written the still, not when it was queued.
    function answerScreenshot(file, ok) {
        const key = file.toString()
        const model = lookupLayer.pendingScreenshots[key]
        if (!model)
            return
        delete lookupLayer.pendingScreenshots[key]
        model.screenshotFinished(ok)
    }

    function beginMining(model, requestId) {
        let entry = lookupLayer.liveMiningEntry(model)
        if (!entry) {
            entry = { "model": model, "requests": [] }
            lookupLayer.liveMinings.push(entry)
        }
        entry.requests.push(requestId)
    }

    // The mine's reply ends it; a model whose popup closed is destroyed now,
    // after its card was added.
    function mineReplied(model, requestId) {
        const entry = lookupLayer.liveMiningEntry(model)
        if (!entry)
            return
        const index = entry.requests.indexOf(requestId)
        if (index < 0)
            return
        entry.requests.splice(index, 1)
        if (entry.requests.length > 0)
            return
        lookupLayer.liveMinings.splice(lookupLayer.liveMinings.indexOf(entry), 1)
        const closing = lookupLayer.closingMinings.indexOf(model)
        if (closing >= 0) {
            lookupLayer.closingMinings.splice(closing, 1)
            model.destroy()
        }
    }

    // Keeps the root and the first position + 1 children; -1 is the root.
    function closeChildrenAbove(position) {
        const first = position + 1
        if (childPopups.count <= first)
            return false
        const models = []
        const minings = []
        for (let i = first; i < childPopups.count; ++i) {
            const entry = childPopups.get(i)
            models.push(entry.entryModel)
            minings.push(entry.entryMining)
        }
        if (minings.includes(lookupLayer.toastMining))
            lookupLayer.toastMining = lookupLayer.miningModel
        childPopups.remove(first, childPopups.count - first)
        // A popup may close while its mine is still in flight; that model
        // lives until the reply, as mineEntry's task does in Swift.
        for (const mining of minings) {
            if (lookupLayer.liveMiningEntry(mining) !== null)
                lookupLayer.closingMinings.push(mining)
            else
                mining.destroy()
        }
        Qt.callLater(() => models.forEach(model => model.destroy()))
        return true
    }

    // VideoLookupCoordinator.dismiss on a child: it and its children go, the
    // parent forgets its selection and playback is untouched.
    function closeChild(position) {
        lookupLayer.closeChildrenAbove(position - 1)
        const parentSurface = (position === 0 ? lookupSurface : childSurfaces.itemAt(position - 1)) as VideoLookupSurface
        if (parentSurface)
            parentSurface.clearDocumentSelection()
    }

    // A selection inside the popup at `position` (-1 for the root).
    function openChild(position, text, sentence, anchor) {
        lookupLayer.closeChildrenAbove(position)
        const model = popupModelComponent.createObject(lookupLayer) as DictionaryPopupModel
        model.lookup(text)
        if (!model.hasResults) {
            model.destroy()
            return
        }
        const mining = miningComponent.createObject(lookupLayer) as MiningViewModel
        mining.setContext(sentence, lookupLayer.videoTitle(lookupLayer.localPath(lookupLayer.videoFile)),
                          "", "")
        // The provider ignores the popup's selection sentence (`_` in
        // VideoPlayerScreen.swift) and mines the active cue.
        lookupLayer.updateVideoMiningContext(mining)
        // One answer per popup: this model's own capture is routed to the
        // engine and answered through it, and the connection outlives the
        // popup while the capture is pending.
        mining.screenshotRequested.connect(path => lookupLayer.requestScreenshot(mining, path))
        mining.replyReady.connect((requestId, payload) =>
            lookupLayer.mineReplied(mining, requestId))
        childPopups.append({ "entryModel": model, "entryMining": mining, "entryAnchor": anchor })
    }

    function closeLookup() {
                lookupLayer.closeChildrenAbove(-1)
        playerLookup.closeLookup()
        lookupLayer.clearHighlight()
    }

    function clearHighlight() {
        lookupLayer.highlightedCueId = ""
        lookupLayer.lookupHighlight = null
    }

    function applyLookupSettings() {
        playerLookup.setLookupSettings(lookupLayer.engine.videoSettings.videoAutoPauseOnLookup === true,
                                      lookupLayer.engine.videoSettings.desktopLookupHoverDelayMs)
    }

    function performLookup(cueId, offset, anchor) {
        lookupLayer.closeChildrenAbove(-1)
        const result = playerLookup.lookupAt(cueId, offset)
        if (!result || Object.keys(result).length === 0) {
            lookupLayer.clearHighlight()
            return
        }
        lookupLayer.lookupAnchor = anchor
        lookupLayer.highlightedCueId = cueId
        lookupLayer.lookupHighlight = result
    }

    function setShiftPressed(pressed) {
        lookupLayer.shiftPressed = pressed
        playerLookup.setShiftPressed(pressed)
        if (!pressed)
            playerLookup.cancelShiftHover()
    }

    // PlaybackEngine.swift VideoPlaybackSource.title: the last path component
    // without its final extension.
    function videoTitle(path) {
        const name = path.substring(path.lastIndexOf("/") + 1)
        const dot = name.lastIndexOf(".")
        return dot > 0 ? name.substring(0, dot) : name
    }

    function localPath(url) {
        const text = url.toString()
        const prefix = "file://"
        const path = text.startsWith(prefix) ? text.substring(prefix.length) : text
        try {
            return decodeURIComponent(path)
        } catch (error) {
            return path
        }
    }

    // MpvItem::screenshot takes a QUrl; a bare path has no file scheme, so
    // the capture would be rejected as not local.
    function fileUrl(path) {
        const segments = (path.startsWith("/") ? path : "/" + path).split("/")
        return "file://" + segments.map(encodeURIComponent).join("/")
    }

    function selectedAudioStreamIndex() {
        const tracks = lookupLayer.engine.tracks
        for (let i = 0; i < tracks.length; ++i) {
            const track = tracks[i]
            if (track.type === "audio" && track.isSelected)
                return track.ffIndex === undefined ? -1 : track.ffIndex
        }
        return -1
    }

    // The popup's model gets the active cue; VideoPlayerScreen.swift's
    // miningContextProvider ignores the popup's own sentence (`_`) and
    // VideoMiningSelectionResolution.resolve uses the cue text instead.
    function updateVideoMiningContext(target) {
        const model = target ? target : lookupLayer.miningModel
        const selection = playerLookup.miningSelection()
        if (!selection || Object.keys(selection).length === 0) {
            model.clearVideoContext()
            return
        }
        const context = {
            "path": lookupLayer.localPath(lookupLayer.videoFile),
            "title": lookupLayer.videoTitle(lookupLayer.localPath(lookupLayer.videoFile)),
            "audioStreamIndex": lookupLayer.selectedAudioStreamIndex(),
            "cueText": selection.cueText,
            "cueStart": selection.cueStart,
            "cueEnd": selection.cueEnd,
            "subtitleDelay": lookupLayer.engine.subtitleDelay,
            "duration": lookupLayer.engine.duration
        }
        if (selection.previousCueText !== undefined)
            context.previousCueText = selection.previousCueText
        if (selection.nextCueText !== undefined)
            context.nextCueText = selection.nextCueText
        model.setVideoContext(context)
    }

    PlayerLookupViewModel {
        id: playerLookup

        onPauseRequested: {
            if (lookupLayer.engine.loaded)
                lookupLayer.engine.paused = true
        }
        onPlayRequested: {
            if (lookupLayer.engine.loaded)
                lookupLayer.engine.paused = false
        }
    }

    function syncPlayback() {
        playerLookup.updatePlayback(lookupLayer.engine.position, lookupLayer.engine.subtitleDelay)
    }

    Binding {
        target: lookupLayer.engine
        property: "nativeSubtitleRendering"
        value: !lookupLayer.textDocumentLoaded
    }

    Connections {
        target: playerLookup

        function onPopupChanged() {
            if (!playerLookup.hasPopup) {
                lookupLayer.closeChildrenAbove(-1)
                lookupLayer.clearHighlight()
                // The shared mining view model must not carry video fields
                // into a later reader or dictionary mine.
                lookupLayer.miningModel.clearVideoContext()
            } else {
                lookupLayer.updateVideoMiningContext()
            }
        }
        function onActiveCueChanged() {
            if (playerLookup.hasPopup)
                lookupLayer.updateVideoMiningContext()
        }
    }

    // ReaderPage.qml gives its DictionaryPopupModel the theme colours; the
    // video popup model is created by the view model, so bind them here.
    Binding {
        target: lookupLayer.popupSurfaceModel
        property: "dark"
        value: Theme.dark
    }
    Binding {
        target: lookupLayer.popupSurfaceModel
        property: "background"
        value: Theme.popupBackground
    }
    Binding {
        target: lookupLayer.popupSurfaceModel
        property: "textColor"
        value: Theme.popupText
    }

    Connections {
        target: lookupLayer.popupSurfaceModel

        function onHtmlChanged() {
            if (lookupLayer.popupSurfaceModel.hasResults)
                lookupSurface.showResults(lookupLayer.popupSurfaceModel.html)
            else
                lookupSurface.clearResults()
        }
    }

    Connections {
        target: lookupLayer.engine

        function onVideoSettingsChanged() {
            lookupLayer.applyLookupSettings()
        }
        function onPositionChanged() {
            lookupLayer.syncPlayback()
        }
        function onSubtitleDelayChanged() {
            lookupLayer.syncPlayback()
        }
        function onPausedChanged() {
            playerLookup.setPlaying(!lookupLayer.engine.paused)
        }
        function onSubtitleDocumentChanged(file, bytes, readable) {
            lookupLayer.externalText = file.toString().length > 0 && readable
            if (lookupLayer.externalText)
                lookupLayer.embeddedText = false
            playerLookup.setSubtitleDocument(file, bytes, readable)
            lookupLayer.syncPlayback()
        }
        // The transcript arrives as an ArrayBuffer, which has byteLength and
        // no length.
        function onEmbeddedTranscriptChanged(bytes, error) {
            lookupLayer.embeddedText = error.length === 0 && bytes.byteLength > 0
            if (lookupLayer.embeddedText) {
                lookupLayer.externalText = false
                playerLookup.setEmbeddedSubtitle(bytes)
            } else {
                playerLookup.setSubtitleDocument("", "", false)
            }
            lookupLayer.syncPlayback()
        }
    }

    Connections {
        target: lookupLayer.miningModel

        function onScreenshotRequested(path) {
            lookupLayer.requestScreenshot(lookupLayer.miningModel, path)
        }

        function onReplyReady(requestId, payload) {
            lookupLayer.mineReplied(lookupLayer.miningModel, requestId)
        }
    }

    Connections {
        target: lookupLayer.engine

        function onScreenshotSaved(file, ok) {
            lookupLayer.answerScreenshot(file, ok)
        }
    }

    Component.onCompleted: {
        lookupLayer.applyLookupSettings()
        playerLookup.setPlaying(!lookupLayer.engine.paused)
    }

    VideoSubtitleOverlay {
        anchors.fill: parent
        bottomObstruction: lookupLayer.subtitleBottomInset
        visible: lookupLayer.textDocumentLoaded && lookupLayer.engine.subtitlesVisible
        engine: lookupLayer.engine
        lookupModel: playerLookup
        paused: lookupLayer.paused
        shiftPressed: lookupLayer.shiftPressed
        highlightedCueId: lookupLayer.highlightedCueId
        lookupHighlight: lookupLayer.lookupHighlight
        onLookupRequested: function(cueId, offset, anchor) {
            lookupLayer.performLookup(cueId, offset, anchor)
        }
    }

    // VideoPlayerScreen.swift shouldShowVideoDismissLayer and
    // dismissVideoOverlaysFromCanvas: while a popup is open, the canvas above
    // the subtitle overlay and below the popup closes it instead of toggling
    // pause or starting another lookup.
    MouseArea {
        anchors.fill: parent
        enabled: playerLookup.hasPopup
        acceptedButtons: Qt.LeftButton
        onClicked: lookupLayer.closeLookup()
    }

    VideoLookupSurface {
        id: lookupSurface
        visible: playerLookup.hasPopup
        popupModel: lookupLayer.popupSurfaceModel
        miningModel: lookupLayer.miningModel
        bottomInset: lookupLayer.bottomInset
        selectionAnchor: lookupLayer.lookupAnchor
        prepareMining: () => lookupLayer.updateVideoMiningContext(lookupLayer.miningModel)
        onDismissRequested: lookupLayer.closeLookup()
        onChildLookupRequested: (text, sentence, anchor) =>
            lookupLayer.openChild(-1, text, sentence, anchor)
        onTapped: {
            if (lookupLayer.closeChildrenAbove(-1))
                lookupSurface.clearDocumentSelection()
        }
        onCommandIssued: lookupLayer.toastMining = lookupLayer.miningModel
        onMineStarted: requestId => lookupLayer.beginMining(lookupLayer.miningModel, requestId)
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

    // One surface per child popup, above the one it was opened from.
    Repeater {
        id: childSurfaces

        model: childPopups

        VideoLookupSurface {
            id: childSurface

            required property var entryModel
            required property var entryMining
            required property var entryAnchor
            required property int index

            child: true
            z: 1 + index
            popupModel: entryModel
            miningModel: entryMining
            bottomInset: lookupLayer.bottomInset
            selectionAnchor: entryAnchor
            prepareMining: () => lookupLayer.updateVideoMiningContext(childSurface.entryMining)
            Component.onCompleted: showResults(popupModel.html)
            onDismissRequested: lookupLayer.closeChild(childSurface.index)
            onChildLookupRequested: (text, sentence, anchor) =>
                lookupLayer.openChild(childSurface.index, text, sentence, anchor)
            onTapped: {
                if (lookupLayer.closeChildrenAbove(childSurface.index))
                    childSurface.clearDocumentSelection()
            }
            onCommandIssued: lookupLayer.toastMining = childSurface.entryMining
            onMineStarted: requestId =>
                lookupLayer.beginMining(childSurface.entryMining, requestId)

            Connections {
                target: childSurface.popupModel

                function onHtmlChanged() {
                    if (childSurface.popupModel.hasResults)
                        childSurface.showResults(childSurface.popupModel.html)
                }
            }
        }
    }
}
