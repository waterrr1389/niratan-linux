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
// The layer owns one PlayerLookupViewModel. Pause and play requests pause and
// resume mpv. The stored videoAutoPauseOnLookup and desktopLookupHoverDelayMs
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
// opens the popup. The popup's generated HTML is loaded from the model's
// htmlChanged, and the theme colours are bound to the model. A no-result
// lookup or any close clears the highlight. The mining context is set when
// the popup opens, again when the active cue changes and immediately before
// each mine command, and closing clears it so a later dictionary mine never
// carries video fields.

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

Item {
    id: lookupLayer

    required property MpvItem engine
    required property MiningViewModel miningModel
    property url videoFile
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
    // The mining screenshot mpv is writing; its screenshotSaved answers the capture.
    property url pendingScreenshot

    function closeLookup() {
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

    function updateVideoMiningContext() {
        const selection = playerLookup.miningSelection()
        if (!selection || Object.keys(selection).length === 0) {
            lookupLayer.miningModel.clearVideoContext()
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
        lookupLayer.miningModel.setVideoContext(context)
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

        // The capture is answered when mpv has written the file, not when the
        // request is queued: the mining capture moves the file right away.
        function onScreenshotRequested(path) {
            const file = lookupLayer.fileUrl(path)
            lookupLayer.pendingScreenshot = file
            if (!lookupLayer.engine.screenshot(file)) {
                lookupLayer.pendingScreenshot = ""
                lookupLayer.miningModel.screenshotFinished(false)
            }
        }
    }

    Connections {
        target: lookupLayer.engine

        function onScreenshotSaved(file, ok) {
            if (lookupLayer.pendingScreenshot.toString() === ""
                    || file.toString() !== lookupLayer.pendingScreenshot.toString())
                return
            lookupLayer.pendingScreenshot = ""
            lookupLayer.miningModel.screenshotFinished(ok)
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
        prepareMining: lookupLayer.updateVideoMiningContext
        onDismissRequested: lookupLayer.closeLookup()
    }
}
