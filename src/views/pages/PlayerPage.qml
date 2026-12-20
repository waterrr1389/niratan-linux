// SPDX-License-Identifier: GPL-3.0-or-later
//
// The chrome is VideoControlBar, following VideoControlsView.swift; this page
// supplies the playback snapshot, the chrome visibility rule and the actions.
// VideoPlayerScreen+OSD.swift specifies the OSD; VideoPlayerScreen+Shortcuts.swift
// and VideoShortcutActions.swift specify keys. VideoPlayerScreen+Chrome.swift
// specifies auto-hide and pointer reveal. Playback goes through MpvItem only.
// Floating theme tokens keep overlays legible over the black video stage.
// The playback bar and study sidebar share the same A-B loop state.
// Episode navigation follows VideoPlaylist.swift (previousURL, nextURL) and
// VideoPlayerViewModel.swift (playPrevious, playNext, onPlaybackEnded); the
// autoplay preference is Core/UserConfig.swift's videoAutoPlayNext.
// Dropped files follow VideoPlayerScreen+Opening.swift
// `handleDroppedFileURLs` and VideoMediaTypes.swift; the wheel volume follows
// VideoVolumeScrollDelta.adjustment and
// VideoPlayerScreen.shouldHandleVideoSurfaceVolumeScroll; the stage cursor
// follows VideoPlayerScreen+Chrome.swift `hidePlaybackChromeAndCursor` and
// `revealPlaybackChrome`. Save Clean Screenshot follows
// VideoControlsView.swift `screenshotButton`/`canSaveScreenshot` and
// VideoPlayerScreen.saveCleanScreenshot. The window aspect follows
// VideoWindowAspectLayout and PlayerPage only exposes the resulting ratio; the
// Video window applies it. The secondary subtitle is a Linux extension that
// mpv draws (rules in mpv_item.h); Shift+V and the bar button flip its stored
// visibility, and the study model never sees it.
// PlayerCommands, PlayerKeyDispatch, PlayerChrome, PlayerControlBar and
// PlayerStudySidebar hold the page's commands, keys, OSD and bar wiring.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Window
import Niratan

Item {
    id: page

    // VideoControlsView.swift: the bar chooses its layout and metrics.
    readonly property bool compactChrome: mpv.videoSettings.videoControlBarLayout === "compactBottom"
    readonly property int seekInterval: Math.floor(mpv.videoSettings.videoSeekInterval)
    // playbackChromeEdgeInset (16) plus metrics.bottomInset (24).
    readonly property int chromeBottomInset: page.compactChrome ? 0 : 40

    // VideoMediaTypes.supportedExtensions, in the same order.
    readonly property var supportedExtensions: [
        "mkv", "webm", "avi", "m4v", "mp4", "mov", "qt",
        "mpg", "mpeg", "ts", "m2ts", "mts", "3gp", "ogv",
        "wmv", "asf", "flv",
        "m4b", "m4a", "mp3", "flac", "opus", "ogg", "oga",
        "weba", "wav", "aac", "aiff", "aif", "ape", "wv"
    ]
    readonly property string extensionList: page.supportedExtensions.join(", ")
    readonly property string extensionPattern: page.supportedExtensions.map(
        function (extension) {
            return "*." + extension
        }).join(" ")

    readonly property real displayTime: page.scrubbing ? page.scrubTime : mpv.position
    readonly property real displayRatio: mpv.duration > 0
        ? Math.max(0, Math.min(1, page.displayTime / mpv.duration))
        : 0

    // The bar is shown while the video is loaded and any of these hold. The
    // paused case follows the page requirement; the others keep the bar from
    // vanishing under the pointer (the window's buttons too) or during a scrub.
    readonly property bool chromeShown: mpv.loaded
        && (page.chromeVisible || mpv.paused || page.barHovered || page.windowButtonsHovered
            || page.scrubbing || page.speedPanelOpen || page.studyOpen
            || page.inspectorOpen || lookupLayer.hasPopup
            || page.timelinePreviewActive)
    // VideoPlayerScreen+Chrome.hidePlaybackChromeAndCursor: only the stage's
    // cursor blanks, and only while the chrome is hidden with the window
    // active. Paused, the Inspector, the study sidebar, the speed panel, a
    // lookup popup, the timeline preview and an inactive window all keep it.
    readonly property bool cursorHidden: mpv.loaded && !page.chromeShown
        && page.Window.window !== null && page.Window.window.active
    // VideoWindowAspectLayout.videoAspectRatio: 0 when no ratio is known.
    readonly property real videoAspectRatio: {
        const ratio = VideoWindowAspect.videoAspectRatio(mpv.videoDisplaySize,
                                                         mpv.aspectRatio, mpv.videoRotation)
        return ratio === null || ratio === undefined ? 0 : ratio
    }
    // VideoWindowChromeController.setVideoLayout fits the requested sidebar width.
    // The displayed width depends on the frame and must not trigger a fit.
    readonly property real studySidebarFitWidth: studyOpen
        ? Math.max(studySidebar.minimumWidth, Math.min(studySidebar.maximumWidth, studySidebar.implicitWidth)) : 0
    // The displayed width follows VideoPlayerScreen.clampedStudySidebarWidth.
    readonly property real studySidebarLayoutWidth: {
        if (!page.studyOpen)
            return 0
        const minimumSurface = 360
        const minimumWidth = studySidebar.minimumWidth
        const maximumWidth = Math.max(minimumWidth,
            Math.min(studySidebar.maximumWidth, page.width - minimumSurface))
        const proposed = Math.max(minimumWidth,
            Math.min(maximumWidth, studySidebar.implicitWidth))
        return VideoWindowAspect.aspectFittingSidebarWidth(Qt.size(page.width, page.height),
                                                           page.fullScreen ? 0
                                                                           : page.videoAspectRatio,
                                                           proposed, minimumWidth,
                                                           maximumWidth)
    }
    signal videoLoaded()
    // VideoControlsView.timelineProgressControl's preview suspends auto-hide.
    readonly property bool timelinePreviewActive: controlBar.timelinePreviewActive
    readonly property bool fullScreen: fullScreenState.active

    // The readiness the shortcut and delay actions use. It normally follows
    // mpv; keeping it as a page property lets headless tests exercise the key
    // handlers without an OpenGL render context.
    property bool playbackReady: mpv.loaded
    property bool chromeVisible: true
    property bool barHovered: false
    property bool windowButtonsHovered: false
    property bool scrubbing: false
    property real scrubTime: 0
    property bool speedPanelOpen: false
    property bool speedPanelHovered: false
    property bool studyOpen: false
    // The window's title strip: the Inspector and the sidebar start below it.
    readonly property real titleBarRoom: (Window.window as ChromeWindow)?.titleBarRoom ?? 0
    // The Inspector panel: VideoPlayerScreen.isInspectorVisible.
    property bool inspectorOpen: false
    property string osdTitle: ""
    property string osdValue: ""
    property real osdMeter: -1
    // The loaded local video, for the video mining context.
    property url videoFile
    // The play state captured before a history jump, restored after its seek.
    property bool historyJumpWasPlaying: true
    // VideoPlayerScreen.model.currentURL != nil: a Video session is open from
    // the open request until unloadVideo, and the library suspends thumbnail
    // generation for its whole lifetime.
    readonly property bool videoSessionActive: page.videoFile.toString().length > 0
    // The library opens the player with its first video already chosen.
    property url initialVideoUrl
    property url initialSubtitleUrl
    property bool startFromBeginning: false
    // A bound subtitle waits for mpv to open the file; sub-add before it fails.
    property url pendingSubtitleUrl
    // VideoControlsView.canSaveScreenshot: a loaded, settled frame of a known
    // display size, with no capture already running.
    readonly property bool canSaveScreenshot: screenshot.canSave
    // VideoPlayerScreen.shouldShowVideoLoadingIndicator: an open with a URL,
    // no loaded file and no error.
    readonly property bool openingVideo: page.videoFile.toString().length > 0
                                         && !mpv.loaded && mpv.error.length === 0

    onStudyOpenChanged: page.scheduleHide()
    onTimelinePreviewActiveChanged: chrome.refreshTimelinePreviewChrome()

    focus: true
    Keys.priority: Keys.BeforeItem
    Keys.onPressed: function (event) {
        page.handleKey(event)
    }
    Keys.onReleased: function (event) {
        keyDispatch.applyKeyDecision(event, PlayerKeys.keyRelease(event.key))
    }

    // The page's commands, key handling and chrome timing live in these
    // objects; the functions below that other files and tests call forward.
    PlayerCommands {
        id: commands

        player: page
        engine: mpv
        sidebar: studySidebar
    }

    PlayerKeyDispatch {
        id: keyDispatch

        player: page
        actions: commands
        engine: mpv
        lookup: lookupLayer
        study: studyModel
    }

    PlayerChrome {
        id: chrome

        player: page
        engine: mpv
        lookup: lookupLayer
    }

    function handleKey(event) {
        keyDispatch.handleKey(event)
    }

    function showOSD(title, value, meter) {
        chrome.showOSD(title, value, meter)
    }

    function notePointerMovement() {
        chrome.notePointerMovement()
    }

    function scheduleHide() {
        chrome.scheduleHide()
    }

    // VideoTimeFormatter.string(from:), in PlayerKeys.
    function formatTime(seconds) {
        return PlayerKeys.formatTime(seconds)
    }

    // VideoPlaybackSpeed.normalized: 0.25...5 in 0.1 steps, with 0.25 kept
    // as the floor for speeds at or below it.
    function formatSpeed(value) {
        return PlayerSpeed.label(value) + "x"
    }

    function speedIs(value) {
        return PlayerSpeed.label(mpv.speed) === PlayerSpeed.label(value)
    }

    // VideoPlayerScreen.delayOSDValue, in PlayerKeys.
    function formatDelay(value) {
        return PlayerKeys.formatDelay(value)
    }

    // VideoVolumeScrollDelta.adjustment, in PlayerKeys: a number, or null
    // when the scroll changes nothing.
    function volumeScrollAdjustment(deltaX, deltaY, precise) {
        return PlayerKeys.volumeScrollAdjustment(deltaX, deltaY, precise)
    }

    function pointInside(item, x, y) {
        if (!item || !item.visible)
            return false
        const local = item.mapFromItem(page, x, y)
        return local.x >= 0 && local.x <= item.width
            && local.y >= 0 && local.y <= item.height
    }

    // VideoPlayerScreen.shouldHandleVideoSurfaceVolumeScroll with
    // videoSurfaceVolumeScrollExcludedRects: only an open video and no lookup
    // popup, and never over the visible bar or the open Inspector.
    function handleVolumeScroll(x, y, deltaX, deltaY, precise) {
        if (page.videoFile.toString().length === 0 || lookupLayer.hasPopup)
            return false
        if (page.chromeShown && page.pointInside(controlBar, x, y))
            return false
        if (page.inspectorOpen && page.pointInside(inspectorPanel, x, y))
            return false
        const delta = page.volumeScrollAdjustment(deltaX, deltaY, precise)
        if (delta === null)
            return false
        const level = PlayerKeys.volumeLevel(mpv.volume + delta)
        mpv.volume = level.volume
        page.showOSD(qsTr("Volume"), level.text, level.meter)
        page.notePointerMovement()
        return true
    }

    // The Inspector mirrors mpv's snapshot; the page pushes it on every
    // signal the panel shows.
    function syncInspectorState() {
        inspectorModel.setPlaybackState(mpv.speed, mpv.subtitleDelay, mpv.audioDelay)
    }

    function toggleInspector() {
        if (page.inspectorOpen) {
            page.inspectorOpen = false
            page.forceActiveFocus()
            page.notePointerMovement()
            return
        }
        inspectorModel.setVideo(page.videoFile, "")
        inspectorModel.setTracks(mpv.tracks)
        page.syncInspectorState()
        page.inspectorOpen = true
        page.chromeVisible = true
        page.notePointerMovement()
    }

    function toggleFullScreen() {
        fullScreenState.toggle()
        page.notePointerMovement()
    }

    function exitFullScreen() {
        fullScreenState.exit()
    }

    VideoFullScreen {
        id: fullScreenState

        window: page.Window.window
    }

    // Clears everything that belongs to the previous clip, so a reused window
    // never shows its title, panels or alert.
    function resetVideoState() {
        page.pendingSubtitleUrl = ""
        page.inspectorOpen = false
        page.studyOpen = false
        page.speedPanelOpen = false
        page.speedPanelHovered = false
        page.osdTitle = ""
        page.osdValue = ""
        page.osdMeter = -1
        chrome.osdTimer.stop()
        controlBar.clearTimelinePreview()
        screenshot.cancelSave()
        if (videoErrorDialog.visible)
            videoErrorDialog.close()
    }

    // Called by the Video window when it closes: stop the player, leave full
    // screen and forget the clip before the window hides.
    function unloadVideo() {
        page.exitFullScreen()
        mpv.unload()
        page.videoFile = ""
        inspectorModel.setVideo("", "")
        page.resetVideoState()
    }

    // VideoPlayerScreen+Opening.handleExternalOpenRequest.
    function openRequest(url, subtitleUrl, fromBeginning) {
        page.resetVideoState()
        page.initialVideoUrl = url
        page.initialSubtitleUrl = subtitleUrl
        page.startFromBeginning = fromBeginning
        page.openVideo(url, fromBeginning)
        page.pendingSubtitleUrl = subtitleUrl
    }

    function closePlayer() {
        const window = page.Window.window
        if (window)
            window.close()
    }

    function openVideo(url, fromBeginning) {
        if (!url || url.toString().length === 0)
            return
        // VideoPlayerScreen+Opening.openPlaylistEpisode leaves the Inspector
        // open; resetVideoState closes it for unloads and fresh opens.
        const keepInspector = page.inspectorOpen
        page.resetVideoState()
        page.inspectorOpen = keepInspector
        page.pendingSubtitleUrl = ""
        page.speedPanelOpen = false
        page.speedPanelHovered = false
        page.chromeVisible = true
        page.osdTitle = ""
        page.osdValue = ""
        chrome.osdTimer.stop()
        page.videoFile = url
        studyModel.setVideo(url)
        inspectorModel.setVideo(url, "")
        inspectorModel.setTracks(mpv.tracks)
        page.syncInspectorState()
        page.forceActiveFocus()
        mpv.open(url, fromBeginning === true)
        page.notePointerMovement()
    }

    // VideoPlayerScreen.swift onPrevious/onNext: the transport buttons and the
    // shortcuts run the same episode command and reveal the controls.
    function playPreviousEpisode() {
        if (!inspectorModel.playPreviousEpisode())
            return false
        page.notePointerMovement()
        return true
    }

    function playNextEpisode() {
        if (!inspectorModel.playNextEpisode())
            return false
        page.notePointerMovement()
        return true
    }

    function toggleTranscript() {
        if (page.studyOpen && studySidebar.selectedTab === 1) {
            page.studyOpen = false
            page.forceActiveFocus()
        } else {
            studySidebar.selectedTab = 1
            page.studyOpen = true
        }
    }

    function loadSubtitle(file: url): bool {
        if (mpv.loadExternalSubtitle(file))
            return true
        page.showSubtitleLoadError()
        return false
    }

    function showSubtitleLoadError() {
        studyModel.reportSubtitleLoadFailure()
        videoErrorDialog.showError(qsTr("Could not load the subtitle file."))
    }

    // VideoPlayerScreen+Opening.handleDroppedFileURLs: the first media file
    // wins and takes the first subtitle with it; otherwise a subtitle loads
    // into the open video, and with no video or no match the drop does nothing.
    function handleDroppedUrls(urls) {
        dropHandler.handleDroppedUrls(urls)
    }

    // VideoPlayerScreen.saveCleanScreenshot's file name: the video stem with
    // ":" replaced by "-", then the current seconds with three decimals.
    function screenshotFileName(seconds) {
        return screenshot.fileName(seconds)
    }

    // VideoControlsView.screenshotButton: the capture is taken before the
    // save panel opens, so the chosen frame cannot move while the user picks
    // a destination.
    function requestScreenshot() {
        screenshot.requestScreenshot()
    }

    // saveCleanScreenshot(destination): capture first, then write the chosen
    // file; an empty destination is ignored.
    function saveCleanScreenshot(destination) {
        screenshot.saveCleanScreenshot(destination)
    }

    function reloadVideoSettings() {
        mpv.reloadVideoSettings()
    }

    // VideoPlayerScreen+Mining.navigateToHistoryItem restores the play state
    // after the resolved seek, including when the jump opens another video.
    function jumpToHistory(id) {
        page.historyJumpWasPlaying = !mpv.paused
        studyModel.jumpToHistory(id)
    }

    function textFieldFocused() {
        var item = page.Window.activeFocusItem
        while (item) {
            if (item instanceof TextInput || item instanceof TextEdit
                    || item instanceof TextField || item instanceof TextArea)
                return true
            item = item.parent
        }
        return false
    }

    MiningViewModel {
        id: mining
    }

    AnkiMiningToast {
        status: lookupLayer.toastMining.toastStatus
        message: lookupLayer.toastMining.toastMessage
    }

    PlayerInspectorViewModel {
        id: inspectorModel
        objectName: "inspectorModel"
        onEpisodeRequested: function (url) { page.openVideo(url, false) }
    }

    PlayerStudyViewModel {
        id: studyModel
        chapters: mpv.chapters
        onSeekRequested: function(seconds) { mpv.seek(seconds) }
        onSubtitleAlignmentRequested: function(delay) {
            if (lookupLayer.hasPopup)
                lookupLayer.closeLookup()
            commands.setSubtitleDelay(delay)
        }
        onChapterRequested: function(id) { mpv.seekToChapter(id) }
        onVideoRequested: function(file) { page.openVideo(file) }
        onHistorySubtitleRequested: function(file, trackId, seconds) {
            if (file.toString().length > 0) {
                page.loadSubtitle(file)
            } else if (trackId > 0) {
                mpv.selectSubtitleTrack(trackId)
            }
            mpv.subtitlesVisible = true
            mpv.seek(seconds)
            mpv.paused = !page.historyJumpWasPlaying
        }
    }

    // The gap policy runs in the engine against the primary transcript the
    // study model parsed, never the filtered window.
    Connections {
        target: studyModel

        function onTranscriptChanged() {
            mpv.setPrimaryCues(studyModel.primaryCues)
        }
    }

    PlayerStudySidebar {
        id: studySidebar
        objectName: "studySidebar"
        open: page.studyOpen
        z: 3 // over the control bar while the sidebar slides out
        anchors.top: page.top
        anchors.right: page.right
        anchors.bottom: page.bottom
        topInset: page.titleBarRoom
        study: studyModel
        player: page
        engine: mpv
        actions: commands
    }

    Component.onCompleted: {
        page.forceActiveFocus()
        if (page.initialVideoUrl.toString().length > 0) {
            page.openVideo(page.initialVideoUrl, page.startFromBeginning)
            page.pendingSubtitleUrl = page.initialSubtitleUrl
        }
    }

    // The player stage is black in both themes: Niratan draws the video
    // surface on black (VideoPlayerScreen.swift), and letterboxing must not
    // follow the window background.
    Rectangle {
        id: stage
        objectName: "playerStage"
        // The stage blanks its pointer while the chrome is hidden; the bar
        // keeps its own pointer.
        readonly property int cursorShape: page.cursorHidden ? Qt.BlankCursor
                                                             : Qt.ArrowCursor
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: page.studyOpen ? studySidebar.left : parent.right
        color: Theme.videoBackground

        MpvItem {
            id: mpv
            objectName: "mpvItem"
            anchors.fill: parent

            onErrorChanged: videoErrorDialog.showError(mpv.error)
            onSubtitleLoadFailed: page.showSubtitleLoadError()
            onSecondarySubtitleLoadFailed: page.showOSD(qsTr("Could not load the secondary subtitles."), "")
            onLoadedChanged: {
                studyModel.setPlaybackReady(mpv.loaded)
                inspectorModel.setTracks(mpv.tracks)
                page.syncInspectorState()
                if (!mpv.loaded)
                    return
                page.videoLoaded()
                if (page.pendingSubtitleUrl.toString().length > 0) {
                    const subtitle = page.pendingSubtitleUrl
                    page.pendingSubtitleUrl = ""
                    page.loadSubtitle(subtitle)
                }
                page.speedPanelOpen = false
                page.speedPanelHovered = false
                page.chromeVisible = true
                if (!videoErrorDialog.visible)
                    page.forceActiveFocus()
                page.notePointerMovement()
            }
            onPositionChanged: studyModel.updatePlayback(mpv.position, mpv.subtitleDelay)
            onSubtitleDelayChanged: {
                studyModel.updatePlayback(mpv.position, mpv.subtitleDelay)
                page.syncInspectorState()
            }
            onTracksChanged: {
                studyModel.setTracks(mpv.tracks)
                inspectorModel.setTracks(mpv.tracks)
            }
            onSpeedChanged: page.syncInspectorState()
            onAudioDelayChanged: page.syncInspectorState()
            onVideoSettingsChanged: studyModel.refreshHistory()
            onSubtitlesVisibleChanged: studyModel.setSubtitlesVisible(mpv.subtitlesVisible)
            onSubtitleCueChanged: studyModel.updateNativeCue(mpv.subtitleText, mpv.subtitleStart,
                                                             mpv.subtitleEnd)
            onSubtitleDocumentChanged: function(file, bytes, readable) {
                studyModel.setSubtitleDocument(file, bytes, readable)
                if (file.toString().length > 0 && !readable)
                    videoErrorDialog.showError(qsTr("Could not read the subtitle file."))
            }
            onEmbeddedTranscriptChanged: function(bytes, error) {
                studyModel.setEmbeddedTranscript(bytes, error)
            }
            onResumeChanged: {
                if (mpv.resumeAvailable)
                    page.showOSD(qsTr("Resumed at %1").arg(page.formatTime(mpv.resumePosition)), "")
            }
            onPausedChanged: {
                if (!mpv.paused)
                    page.scheduleHide()
            }
            onEnded: {
                page.chromeVisible = true
                page.forceActiveFocus()
                // VideoPlayerViewModel.onPlaybackEnded: only EOF consults the
                // stored autoplay flag, and only when it is currently true.
                if (mpv.videoSettings.videoAutoPlayNext)
                    page.playNextEpisode()
            }
        }

        // The window's title strip, as Mac's transparent title bar over the
        // video: above the picture and the stage's own taps, beneath the
        // stage's overlays and the study sidebar.
        TitleBarArea {
            width: stage.width
            height: Theme.windowTitleBarHeight
        }

        // VideoPlayerScreen.swift draws the overlay and the lookup popup in
        // the video canvas above the surface.
        VideoLookupLayer {
            id: lookupLayer
            anchors.fill: parent
            z: 2
            engine: mpv
            miningModel: mining
            videoFile: page.videoFile
            paused: mpv.paused
            bottomInset: page.compactChrome ? 28 : 56
            subtitleBottomInset: page.chromeShown
                ? Math.max(0, stage.y + stage.height - controlBar.y) + Theme.inspectorOverlayBarGap
                : 0
        }
    }

    MouseArea {
        anchors.fill: stage
        acceptedButtons: Qt.NoButton
        hoverEnabled: true
        cursorShape: stage.cursorShape
        onPositionChanged: page.notePointerMovement()
        onExited: page.scheduleHide()
    }

    PlayerStageInput {
        surface: stage
        inspector: inspectorPanel
        inspectorOpen: page.inspectorOpen
        tapsEnabled: page.playbackReady
        volumeScroll: page.handleVolumeScroll
        onCloseInspectorRequested: {
            page.inspectorOpen = false
            page.forceActiveFocus()
            page.notePointerMovement()
        }
        onPauseToggleRequested: commands.togglePause()
        onFullScreenToggleRequested: page.toggleFullScreen()
    }

    PlayerEmptyState {
        objectName: "playerEmptyState"
        anchors.fill: stage
        visible: page.videoFile.toString().length === 0
        onFileChosen: function (file) { page.openVideo(file, false) }
    }

    PlayerLoadingOverlay {
        anchors.fill: stage
        z: 50
        visible: page.openingVideo
    }

    PlayerOsd {
        anchors.top: stage.top
        anchors.left: stage.left
        title: page.osdTitle
        value: page.osdValue
        meter: page.osdMeter
    }

    PlayerControlBar {
        id: controlBar

        objectName: "videoControlBar"
        z: 2
        anchors.horizontalCenter: stage.horizontalCenter
        y: page.compactChrome
           ? Math.max(0, stage.height - controlBar.height)
           : Math.max(16, stage.height - page.chromeBottomInset - controlBar.height)
        availableWidth: stage.width
        player: page
        engine: mpv
        actions: commands
        study: studyModel
        inspector: inspectorModel
        sidebar: studySidebar
        menu: openMenu
    }

    PlayerLookupFocus {
        focusTarget: page
        popupLayer: lookupLayer
        onPopupShown: {
            page.chromeVisible = true
            chrome.hideTimer.stop()
        }
        onPopupHidden: page.scheduleHide()
    }

    VideoErrorDialog {
        id: videoErrorDialog

        focusTarget: page
    }

    // VideoPlayerScreen+Opening's `.onDrop` and saveCleanScreenshot. The save
    // panel is owned by PlayerScreenshot (`screenshotFileDialog`), which
    // captures before opening it.
    PlayerDropHandler {
        id: dropHandler

        dropTarget: stage
        supportedExtensions: page.supportedExtensions
        videoFile: page.videoFile
        blocked: lookupLayer.hasPopup
        onMediaDropped: function (media, subtitle) {
            page.openVideo(media, false)
            if (String(subtitle).length > 0)
                page.pendingSubtitleUrl = subtitle
        }
        onSubtitleDropped: function (file) { page.loadSubtitle(file) }
    }

    PlayerScreenshot {
        id: screenshot

        engine: mpv
        videoFile: page.videoFile
        onSaved: {
            page.showOSD(qsTr("Screenshot Saved"), "")
            page.notePointerMovement()
        }
        onFailed: {
            videoErrorDialog.showError(qsTr("Unable to save the video screenshot."))
            page.notePointerMovement()
        }
    }

    // Popups are not items, so the page exposes item handles that mirror their
    // visibility and forward close(), for tests and for the bar wiring.
    Item {
        objectName: "videoOpenMenu"
        visible: openMenu.visible

        function close() {
            openMenu.close()
        }
    }

    VideoInspectorPanel {
        id: inspectorPanel

        engine: mpv
        model: inspectorModel
        open: page.inspectorOpen
        z: 1
        anchors.top: stage.top
        anchors.right: stage.right
        anchors.topMargin: Theme.inspectorOverlayInset + page.titleBarRoom
        anchors.rightMargin: Theme.inspectorOverlayInset
        maximumWidth: stage.width - 2 * Theme.inspectorOverlayInset
        // VideoPlayerScreen.inspectorOverlayBottomInset over the rendered bar;
        // the panel follows its content up to that room.
        maximumHeight: stage.height - Theme.inspectorOverlayInset - page.titleBarRoom - (page.compactChrome
            ? controlBar.height + Theme.inspectorOverlayBarGap
            : Theme.inspectorOverlayInset + Theme.inspectorFloatingBarInset
              + controlBar.height + Theme.inspectorOverlayBarGap)

        onCloseRequested: {
            page.inspectorOpen = false
            page.forceActiveFocus()
            page.notePointerMovement()
        }
        onSelectEpisodeRequested: function (url) { page.openVideo(url, false) }
        onSelectTrackRequested: function (type, id) { commands.applyTrackSelection(type, id) }
        onSpeedRequested: function (value) { commands.setSpeed(value) }
        onSubtitleDelayRequested: function (seconds) { commands.applySubtitleDelay(seconds) }
        onAudioDelayRequested: function (seconds) { commands.applyAudioDelay(seconds) }
        onOpenSubtitleFileRequested: function (file) { page.loadSubtitle(file) }
        onOpenTranscriptRequested: {
            studySidebar.selectedTab = 1
            page.studyOpen = true
            page.inspectorOpen = false
            page.forceActiveFocus()
        }
    }

    VideoOpenMenu {
        id: openMenu

        extensionPattern: page.extensionPattern
        onVideoChosen: (file, fromBeginning) => page.openVideo(file, fromBeginning)
        onSelectionCanceled: page.forceActiveFocus()
    }

}
