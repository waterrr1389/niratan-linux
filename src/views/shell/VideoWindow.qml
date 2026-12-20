// SPDX-License-Identifier: GPL-3.0-or-later
//
// The dedicated Video window, following NativeMac/VideoWindowPresenter.swift,
// Features/Video/VideoWindowCoordinator.swift and
// Features/Video/VideoPlayerScreen.swift `body`.
//
// MainWindow creates one window, after its first frame or at the first open,
// whichever comes first, and keeps it, as it does ReaderWindow.
// Opening shows or raises it and hands the absolute path, bound subtitle and
// from-beginning flag to PlayerPage; while it is open another open replaces the
// media in the same window. Closing hides it, unloads and resets the player and
// reports `videoClosed` so the library refreshes its playback history. The
// next open drops a full-screen state and applies the default frame again
// before showing the window, except that a window that was maximized when it
// closed opens maximized again over that default frame, also after a restart,
// through settings.json's videoWindowMaximized. Full screen is not
// remembered; a window closed in full screen keeps the state it entered full
// screen from.
//
// Geometry: default 1132x637 scaled down on both axes together when the
// screen is smaller than that, centred on the available area of the main
// window's screen, minimum 285x120 and no maximum. QML's Screen only reports
// the whole virtual desktop's available size, so the per-screen area comes
// from VideoWindowAspect.availableGeometry. While the Inspector is open the
// minimum height is 360 and a shorter window grows, keeping its fixed
// controls and a scrolling viewport above the playback bar; closing the
// Inspector restores the 120 minimum without shrinking the window.
//
// In windowed mode the window follows the video aspect ratio: the video
// height is the current height clamped by the screen, and the width is that
// height times the ratio plus the requested study sidebar width. The window
// fits on video load, aspect or sidebar requests, and after restoring from
// maximized or full screen. Desktop resizes preserve the frame and letterbox
// the video.
//
// The window is a frameless ChromeWindow: PlayerPage's top strip over the
// stage moves it while windowed; full screen has no strip and no resize band.
// The window buttons sit in the top trailing corner, over the stage or the
// open study sidebar, and while a video plays they show with the playback
// chrome on the control bar's motion.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Window
import Niratan

ChromeWindow {
    id: videoWindow

    objectName: "videoWindow"
    title: qsTr("Video")
    minimumWidth: Theme.videoWindowMinimumWidth
    minimumHeight: player.inspectorOpen ? Theme.videoWindowInspectorMinimumHeight
                                        : Theme.videoWindowMinimumHeight
    visible: false
    surfaceColor: Theme.videoBackground
    roundCorners: false

    signal videoClosed()

    // The player's session flag, forwarded to the library page so poster
    // generation pauses while this window has a video loaded.
    readonly property bool videoSessionActive: player.videoSessionActive

    // The first show places the frame. openVideo applies the default frame
    // again to a closed window, as VideoWindowPresenter makes a fresh window
    // after windowWillClose.
    property bool placed: false
    // VideoWindowPresenter uses NSApp.keyWindow?.screen; the shell hands in
    // the main window so the frame lands on its display.
    property Window ownerWindow

    // VideoPlayerScreen.videoWindowAspectRatio and the sidebar width the fit
    // reserves.
    readonly property real videoAspectRatio: player.videoAspectRatio
    readonly property real studySidebarWidth: player.studySidebarFitWidth
    property bool fitOnRestore: false
    // Whether the next open of a closed window shows it maximized. Only the
    // visible window's Maximized and Windowed states change it, so entering
    // full screen keeps the state it was entered from, and closing stops the
    // tracking because the player leaves full screen as it unloads.
    property bool restoreMaximized: VideoWindowAspect.storedWindowMaximized()
    property bool closingWindow: false
    // A window shown maximized from closed has no normal frame of its own: Qt
    // drops the platform window on close. Leaving that state applies the
    // default frame on the screen the window was maximized on, recorded while
    // it is in that state, instead of the aspect fit.
    property bool defaultFrameOnRestore: false
    property var restoreArea: null

    onMinimumHeightChanged: {
        if (videoWindow.visibility === Window.Windowed
                && videoWindow.height < videoWindow.minimumHeight)
            videoWindow.height = videoWindow.minimumHeight
    }

    onVideoAspectRatioChanged: Qt.callLater(videoWindow.applyVideoAspectFit)
    onStudySidebarWidthChanged: Qt.callLater(videoWindow.applyVideoAspectFit)
    onVisibilityChanged: function(visibility) {
        restoreFit.stop()
        if (videoWindow.visible && !videoWindow.closingWindow
                && (visibility === Window.Maximized || visibility === Window.Windowed))
            videoWindow.rememberMaximized(visibility === Window.Maximized)
        if (visibility === Window.Maximized || visibility === Window.FullScreen) {
            fitOnRestore = true
            videoWindow.restoreArea = videoWindow.screenArea(videoWindow)
        } else if (visibility === Window.Windowed && fitOnRestore) {
            fitOnRestore = false
            // Qt can report Windowed before the compositor restores the size.
            restoreFit.start()
        } else if (visibility === Window.Hidden) {
            fitOnRestore = false
            defaultFrameOnRestore = false
        }
    }
    onScreenChanged: {
        if (videoWindow.visibility === Window.Maximized
                || videoWindow.visibility === Window.FullScreen)
            videoWindow.restoreArea = videoWindow.screenArea(videoWindow)
    }
    onWidthChanged: {
        if (restoreFit.running)
            restoreFit.restart()
    }
    onHeightChanged: {
        if (restoreFit.running)
            restoreFit.restart()
    }

    Timer {
        id: restoreFit

        interval: 150
        onTriggered: {
            if (videoWindow.defaultFrameOnRestore) {
                videoWindow.defaultFrameOnRestore = false
                Qt.callLater(videoWindow.applyDefaultGeometry, videoWindow.restoreArea)
            } else {
                Qt.callLater(videoWindow.applyVideoAspectFit)
            }
        }
    }

    onVisibleChanged: {
        if (videoWindow.visible)
            videoWindow.closingWindow = false
        if (videoWindow.visible && !videoWindow.placed) {
            videoWindow.placed = true
            Qt.callLater(videoWindow.applyDefaultGeometry)
        }
    }

    // The available area of one screen, or null when it has none.
    function screenArea(target) {
        if (!target)
            return null
        const area = VideoWindowAspect.availableGeometry(target)
        return area.width > 0 && area.height > 0 ? area : null
    }

    // The area the content may fill with the frame on the window's own screen;
    // the window may have moved away from the screen it was opened on.
    // VideoWindowAspectLayout.clampedFrame keeps the whole frame on the
    // visible frame, so the title bar is taken off when the platform reports
    // one.
    function availableArea() {
        const area = VideoWindowAspect.availableContentGeometry(videoWindow)
        if (area.width > 0 && area.height > 0)
            return area
        return videoWindow.screenArea(videoWindow.ownerWindow)
    }

    // VideoWindowAspectLayout.fittedContentSize applied to the content area:
    // keep the current height within the screen, derive the width from the
    // ratio plus the visible sidebar, clamp to the screen, keep the top edge
    // and respect the minimum frame.
    function fitVideoWindow(ratio, sidebarWidth) {
        if (!(ratio > 0) || !isFinite(ratio) || videoWindow.visibility !== Window.Windowed)
            return
        const area = videoWindow.availableArea()
        if (!area)
            return
        const fitted = VideoWindowAspect.fittedContentSize(
                           Qt.size(videoWindow.width, videoWindow.height), ratio,
                           Math.max(0, sidebarWidth), Qt.size(area.width, area.height))
        const targetHeight = Math.max(videoWindow.minimumHeight, Math.round(fitted.height))
        const targetWidth = Math.max(videoWindow.minimumWidth,
                                     Math.round(targetHeight * ratio + Math.max(0, sidebarWidth)))
        videoWindow.width = Math.min(targetWidth, area.width)
        videoWindow.height = Math.min(targetHeight, area.height)
        videoWindow.x = Math.round(Math.max(area.x,
            Math.min(videoWindow.x, area.x + area.width - videoWindow.width)))
        videoWindow.y = Math.round(Math.max(area.y,
            Math.min(videoWindow.y, area.y + area.height - videoWindow.height)))
    }

    function applyVideoAspectFit() {
        if (!restoreFit.running)
            videoWindow.fitVideoWindow(videoWindow.videoAspectRatio, videoWindow.studySidebarWidth)
    }

    function rememberMaximized(maximized) {
        if (videoWindow.restoreMaximized === maximized)
            return
        videoWindow.restoreMaximized = maximized
        VideoWindowAspect.storeWindowMaximized(maximized)
    }

    // VideoWindowPresenter.open: reuse the window for every request.
    // A closed window comes back as a fresh window: normal state and the
    // default frame, set before it is shown, then maximized
    // over that frame when it closed maximized.
    function openVideo(url, subtitleUrl, fromBeginning) {
        player.openRequest(url, subtitleUrl, fromBeginning)
        // show() is showNormal() on Linux, so a shown window is only restored
        // from minimized, into the state it was minimized from.
        if (!videoWindow.visible) {
            VideoWindowAspect.clearWindowStates(videoWindow)
            videoWindow.applyDefaultGeometry()
            if (videoWindow.restoreMaximized) {
                videoWindow.defaultFrameOnRestore = true
                videoWindow.showMaximized()
            } else {
                videoWindow.show()
            }
        } else if (videoWindow.visibility === Window.Minimized) {
            if (videoWindow.restoreMaximized)
                videoWindow.showMaximized()
            else
                videoWindow.showNormal()
        }
        videoWindow.raise()
        videoWindow.requestActivate()
    }

    function reloadVideoSettings() {
        player.reloadVideoSettings()
    }

    // VideoWindowPresenter.defaultVideoWindowFrame: scale both axes together
    // to fit the main window's screen, or the given screen area, and centre
    // the frame on it.
    function applyDefaultGeometry(targetArea) {
        if (videoWindow.visible && videoWindow.visibility !== Window.Windowed)
            return
        const area = targetArea || videoWindow.screenArea(videoWindow.ownerWindow)
                     || videoWindow.screenArea(videoWindow)
        if (!area) {
            videoWindow.width = 1132
            videoWindow.height = 637
            videoWindow.x = 0
            videoWindow.y = 0
            return
        }
        const scale = Math.min(1, area.width / 1132, area.height / 637)
        videoWindow.width = Math.round(1132 * scale)
        videoWindow.height = Math.round(637 * scale)
        videoWindow.x = Math.round(area.x + (area.width - videoWindow.width) / 2)
        videoWindow.y = Math.round(area.y + (area.height - videoWindow.height) / 2)
        if (videoWindow.videoAspectRatio > 0)
            Qt.callLater(videoWindow.applyVideoAspectFit)
    }

    Component.onCompleted: Qt.callLater(applyDefaultGeometry)

    // Closing keeps the window but unloads the clip, clears its transient
    // state and lets the library refresh its history.
    onClosing: {
        videoWindow.closingWindow = true
        player.unloadVideo()
        videoClosed()
    }

    PlayerPage {
        id: player

        objectName: "videoPlayerPage"
        anchors.fill: parent
        windowButtonsHovered: windowButtons.buttonsHovered
        onVideoLoaded: Qt.callLater(videoWindow.applyVideoAspectFit)
    }

    WindowButtons {
        id: windowButtons

        z: 2
        anchors.right: parent.right
        anchors.rightMargin: Theme.windowButtonsInset
        y: Theme.windowButtonsInset
        framed: true
        hoverHeight: videoWindow.titleBarRoom
        shown: !player.playbackReady || player.chromeShown
        distance: -Theme.playerChromeRise
    }
}
