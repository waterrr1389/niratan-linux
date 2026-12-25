// SPDX-License-Identifier: GPL-3.0-or-later
//
// Playback goes through MpvItem only. The secondary subtitle is drawn by mpv
// (rules in mpv_item.h) and the study model never sees it. The page exposes the
// video aspect ratio; the Video window applies it.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Window
import Niratan

Item {
    id: page

    readonly property bool compactChrome: mpv.videoSettings.videoControlBarLayout === "compactBottom"
    readonly property int seekInterval: Math.floor(mpv.videoSettings.videoSeekInterval)
    // The edge inset (16) plus the bar's bottom inset (24).
    readonly property int chromeBottomInset: page.compactChrome ? 0 : 40

    readonly property real displayTime: page.scrubbing ? page.scrubTime : mpv.position
    readonly property real displayRatio: mpv.duration > 0
        ? Math.max(0, Math.min(1, page.displayTime / mpv.duration))
        : 0

    // The bar is shown while the video is loaded and any of these hold. The
    // conditions besides paused keep the bar from vanishing under the pointer
    // (the window's buttons too) or during a scrub.
    readonly property bool chromeShown: mpv.loaded
        && (page.chromeVisible || mpv.paused || page.barHovered || page.windowButtonsHovered
            || page.scrubbing || page.speedPanelOpen || page.studyOpen
            || page.inspectorOpen || lookupLayer.hasPopup
            || page.timelinePreviewActive || openMenu.visible)
    // Only the stage's cursor blanks, and only while the chrome is hidden with
    // the window active. Paused, the Inspector, the study sidebar, the speed
    // panel, a lookup popup, the timeline preview, the Open Video menu and an
    // inactive window all keep it.
    readonly property bool cursorHidden: mpv.loaded && !page.chromeShown
        && page.Window.window !== null && page.Window.window.active
    // 0 when no ratio is known.
    readonly property real videoAspectRatio: {
        const ratio = VideoWindowAspect.videoAspectRatio(mpv.videoDisplaySize,
                                                         mpv.aspectRatio, mpv.videoRotation)
        return ratio === null || ratio === undefined ? 0 : ratio
    }
    // The window fits the requested sidebar width. The displayed width depends
    // on the frame and must not trigger a fit.
    readonly property real studySidebarFitWidth: studyOpen
        ? Math.max(studySidebar.minimumWidth, Math.min(studySidebar.maximumWidth, studySidebar.implicitWidth)) : 0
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
    signal subtitleSettingsRequested(string section)
    // The timeline preview suspends auto-hide.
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
    // What the window's own buttons lie over: the picture, unless the study
    // sidebar has their corner or nothing plays.
    readonly property Item cornerPicture: page.playbackReady && !page.studyOpen ? mpv : null
    // The window's title strip: the Inspector and the sidebar start below it.
    readonly property real titleBarRoom: (Window.window as ChromeWindow)?.titleBarRoom ?? 0
    property bool inspectorOpen: false
    property string osdTitle: ""
    property string osdValue: ""
    property real osdMeter: -1
    // The loaded local video, for the video mining context.
    property url videoFile
    // The play state captured before a history jump, restored after its seek.
    property bool historyJumpWasPlaying: true
    // A Video session is open from the open request until unloadVideo, and the
    // library suspends thumbnail generation for its whole lifetime.
    readonly property bool videoSessionActive: page.videoFile.toString().length > 0
    // The library opens the player with its first video already chosen.
    property url initialVideoUrl
    property url initialSubtitleUrl
    property bool startFromBeginning: false
    // A bound subtitle waits for mpv to open the file; sub-add before it fails.
    property url pendingSubtitleUrl
    // A loaded, settled frame of a known display size, with no capture already
    // running.
    readonly property bool canSaveScreenshot: screenshot.canSave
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

    function formatTime(seconds) {
        return PlayerKeys.formatTime(seconds)
    }

    // 0.25...5 in 0.1 steps, with 0.25 kept as the floor for speeds at or
    // below it.
    function formatSpeed(value) {
        return PlayerSpeed.label(value) + "×"
    }

    function speedIs(value) {
        return PlayerSpeed.label(mpv.speed) === PlayerSpeed.label(value)
    }

    function formatDelay(value) {
        return PlayerKeys.formatDelay(value)
    }

    // A number, or null when the scroll changes nothing.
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

    // Only an open video and no lookup popup, and never over the visible bar or
    // the open Inspector.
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

    function closeSpeedPanel() {
        page.speedPanelOpen = false
        page.speedPanelHovered = false
        page.forceActiveFocus()
        page.notePointerMovement()
    }

    function closeInspector() {
        page.inspectorOpen = false
        page.forceActiveFocus()
        page.notePointerMovement()
    }

    function toggleInspector() {
        if (page.inspectorOpen) {
            page.closeInspector()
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
        subtitleSearch.stop()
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
        // Changing playlist episodes leaves the Inspector open; resetVideoState
        // closes it for unloads and fresh opens.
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

    // The transport buttons and the shortcuts run the same episode command and
    // reveal the controls.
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

    // The first media file wins and takes the first subtitle with it; otherwise
    // a subtitle loads into the open video, and with no video or no match the
    // drop does nothing.
    function handleDroppedUrls(urls) {
        dropHandler.handleDroppedUrls(urls)
    }

    // The video stem with ":" replaced by "-", then the current seconds with
    // three decimals.
    function screenshotFileName(seconds) {
        return screenshot.fileName(seconds)
    }

    // The capture is taken before the save panel opens, so the chosen frame
    // cannot move while the user picks a destination.
    function requestScreenshot() {
        screenshot.requestScreenshot()
    }

    // Capture first, then write the chosen file; an empty destination is
    // ignored.
    function saveCleanScreenshot(destination) {
        screenshot.saveCleanScreenshot(destination)
    }

    function reloadVideoSettings() {
        mpv.reloadVideoSettings()
    }

    // A history jump restores the play state after the resolved seek, including
    // when the jump opens another video.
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
        backdrop: mpv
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

    // The player stage is black in both themes: letterboxing must not follow
    // the window background.
    Rectangle {
        id: stage
        objectName: "playerStage"
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: page.studyOpen ? studySidebar.left : parent.right
        color: Theme.videoBackground

        // A handler, as an area over the stage would take the hover of the
        // subtitles and the lookup card.
        HoverHandler {
            id: stageHover

            property point last

            // The point also changes without a move, on every frame.
            onPointChanged: {
                const at = stageHover.point.position
                if (!stageHover.hovered || (at.x === stageHover.last.x && at.y === stageHover.last.y))
                    return
                stageHover.last = at
                page.notePointerMovement()
            }
            onHoveredChanged: {
                if (!stageHover.hovered)
                    page.scheduleHide()
            }
        }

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
                // Only EOF consults the stored autoplay flag, and only when it
                // is currently true.
                if (mpv.videoSettings.videoAutoPlayNext)
                    page.playNextEpisode()
            }
        }

        // The window's title strip: above the picture and the stage's own taps,
        // beneath the stage's overlays and the study sidebar.
        TitleBarArea {
            width: stage.width
            height: Theme.windowTitleBarHeight
        }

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

    // Over the subtitles' and the card's own cursors.
    MouseArea {
        anchors.fill: stage
        visible: page.cursorHidden
        acceptedButtons: Qt.NoButton
        cursorShape: Qt.BlankCursor
    }

    PlayerStageInput {
        surface: stage
        inspector: inspectorPanel
        inspectorOpen: page.inspectorOpen
        speedPanelOpen: page.speedPanelOpen
        tapsEnabled: page.playbackReady
        volumeScroll: page.handleVolumeScroll
        onCloseSpeedPanelRequested: page.closeSpeedPanel()
        onCloseInspectorRequested: page.closeInspector()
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
        backdrop: mpv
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

    // Escape reaches the page's keys unless the card's web view has the
    // keyboard, which keeps it.
    Shortcut {
        sequence: "Esc"
        context: Qt.WindowShortcut
        enabled: lookupLayer.hasPopup
        onActivated: lookupLayer.closeLookup()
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

    // The save panel is owned by PlayerScreenshot (`screenshotFileDialog`),
    // which captures before opening it.
    PlayerDropHandler {
        id: dropHandler

        dropTarget: stage
        supportedExtensions: inspectorModel.supportedExtensions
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

        backdrop: mpv
        engine: mpv
        model: inspectorModel
        open: page.inspectorOpen
        z: 1
        anchors.top: stage.top
        anchors.right: stage.right
        anchors.topMargin: Theme.inspectorOverlayInset + page.titleBarRoom
        anchors.rightMargin: Theme.inspectorOverlayInset
        maximumWidth: stage.width - 2 * Theme.inspectorOverlayInset
        // Bounded by the rendered bar; the panel follows its content up to that
        // room.
        maximumHeight: stage.height - Theme.inspectorOverlayInset - page.titleBarRoom - (page.compactChrome
            ? controlBar.height + Theme.inspectorOverlayBarGap
            : Theme.inspectorOverlayInset + Theme.inspectorFloatingBarInset
              + controlBar.height + Theme.inspectorOverlayBarGap)

        onCloseRequested: page.closeInspector()
        onSelectEpisodeRequested: function (url) { page.openVideo(url, false) }
        onSelectTrackRequested: function (type, id) { commands.applyTrackSelection(type, id) }
        onSpeedRequested: function (value) { commands.setSpeed(value) }
        onSubtitleDelayRequested: function (seconds) { commands.applySubtitleDelay(seconds) }
        onAudioDelayRequested: function (seconds) { commands.applyAudioDelay(seconds) }
        onOpenSubtitleFileRequested: function (file) { page.loadSubtitle(file) }
        onFindSubtitlesRequested: subtitleSearch.showVideo(page.videoFile, inspectorModel.displayTitle,
                                                           mpv.duration)
        onOpenTranscriptRequested: {
            studySidebar.selectedTab = 1
            page.studyOpen = true
            page.inspectorOpen = false
            page.forceActiveFocus()
        }
    }

    SubtitleSearchPanel {
        id: subtitleSearch

        onClosed: page.forceActiveFocus()
        onSettingsRequested: section => page.subtitleSettingsRequested(section)
        onInstalled: subtitle => {
            if (page.loadSubtitle(subtitle))
                page.showOSD(qsTr("Subtitles Added"), "")
        }
    }

    VideoOpenMenu {
        id: openMenu

        extensionPattern: "*." + inspectorModel.supportedExtensions.join(" *.")
        onVideoChosen: (file, fromBeginning) => page.openVideo(file, fromBeginning)
        onSelectionCanceled: page.forceActiveFocus()
    }

    SecondClickShield {
        z: 4 // over the study sidebar
        open: page.studyOpen || page.inspectorOpen || lookupLayer.hasPopup
    }
}
