// SPDX-License-Identifier: GPL-3.0-or-later
//
// The reader window's page. The chapter web view fills the whole content
// rectangle on the reader page colour, and the open tools float above it
// following NativeMac/NativeReaderView.swift (NativeReaderView.body,
// NativeReaderLoader.body): onTapOutside and focus mode, the side-panel
// dismiss layer, nativeTopInfoOverlay, nativeBottomInfoOverlay,
// nativeBottomControls, toggleSidePanel and updateReaderContentCoverage, the
// .gallery overlay with GalleryView.swift, the Jump to alert of
// Features/Reader/Search/ReaderGoToView.swift, and the Sasayaki inspector of
// Features/Sasayaki/SasayakiSheet.swift. The focus-mode key follows
// Features/Reader/ReaderShortcutActions.swift `toggleFocusMode` and
// NativeReaderView's `handleReaderToggleFocusModeShortcut`.
//
// The page owns the single active tool: Go to opens on the leading edge, the
// Appearance, Statistics and Sasayaki inspectors on the trailing edge, and the
// Gallery covers everything above the panels. Opening another tool replaces
// the open one; pressing the same Go to, Appearance or Statistics button again
// closes it, while Sasayaki always opens its inspector. A click outside an open
// side panel closes only the panel, so focus mode stays off. Escape closes a
// side panel even while the chapter has focus; in the gallery it first closes
// the preview and then the gallery.
//
// Swift's ReaderLyricsModeView has no Linux backing and is not drawn; ッツ auto
// sync runs on book open, 30 s after reading saves a position (the reader's
// scheduleAutoExport) and on window close through SyncSettingsViewModel, and
// an imported result reloads the reader and the audiobook position. A reading
// progress conflict found when the book opens asks over the page in
// SyncConflictDialog, the ttu counterpart of the reader's Fushi conflict
// sheet (an owner decision; Swift has no ttu prompt). The web view keeps the live chapter, restore
// revision, selection and highlight menu, page turns, lookup anchoring, cue
// callbacks and the activated-link policy of the WebKit coordinator. A matching
// same-spine link runs in the open document and reports its progress back as a
// programmatic destination.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Window
import QtWebChannel
import QtWebEngine
import Niratan
import "../reader/reader_link.js" as ReaderLink

Item {
    id: page
    focus: true

    signal backRequested()

    // The one open tool: "", "goTo", "appearance", "statistics", "sasayaki" or
    // "gallery".
    property string activeTool: ""
    property bool focusMode: false
    property SettingsViewModel appearanceSettingsModel
    // A QString fragment reaches QML as "" whether the link omitted it or
    // ended with '#', so the page keeps the activated link's own presence.
    property bool linkFragmentPresent: false

    readonly property bool readerWindowActive: Window.window ? Window.window.active : true
    readonly property bool leadingPanelRequested: activeTool === "goTo"
    readonly property bool trailingPanelRequested: activeTool === "appearance"
                                                   || activeTool === "statistics"
                                                   || activeTool === "sasayaki"
    readonly property bool sidePanelOpen: leadingPanelRequested || trailingPanelRequested
    // updateReaderContentCoverage: every tool but Statistics covers the reader.
    readonly property bool statisticsContextActive: visible && readerWindowActive
        && (activeTool === "" || activeTool === "statistics")
    readonly property bool fontSizeShortcutsEnabled: visible && ReaderViewModel.hasBook
        && appearanceSettingsModel !== null && !lookupHasFocus()

    function lookupHasFocus(): bool {
        let item = page.Window.activeFocusItem
        while (item) {
            if (item.objectName === "readerLookupSurface")
                return true
            item = item.parent
        }
        return false
    }

    // ReaderShortcutActions.toggleFocusMode is a plain key, so a focused text
    // field (a dialog's or the Go to panel's) owns it instead.
    function textInputHasFocus(): bool {
        let item = page.Window.activeFocusItem
        while (item) {
            if (item instanceof TextField || item instanceof TextInput
                    || item instanceof TextEdit)
                return true
            item = item.parent
        }
        return false
    }

    function refreshAppearanceSettings() {
        const previous = appearanceSettingsModel
        appearanceSettingsModel = settingsComponent.createObject(page)
        if (previous)
            previous.destroy()
    }

    function dismissLookup(resumePausedPlayback) {
        lookupSurface.dismiss(resumePausedPlayback !== false)
        lookupModel.clear()
        web.runJavaScript("window.hoshiSelection?.clearSelection()")
    }

    function createHighlight(color) {
        const url = ReaderViewModel.chapterUrl
        const script = ReaderViewModel.highlightScript(color)
        if (script.length)
            web.runJavaScript(script, result => ReaderViewModel.addHighlight(url, color, result))
    }

    function turnPage(forward) {
        const script = ReaderViewModel.pageTurnScript(forward)
        if (script.length === 0)
            return
        if (lookupModel.hasResults)
            dismissLookup()
        const url = ReaderViewModel.chapterUrl
        web.runJavaScript(script, function (result) {
            if (url !== ReaderViewModel.chapterUrl)
                return
            ReaderViewModel.handlePageTurnResult(forward, result)
            if (url === ReaderViewModel.chapterUrl)
                syncProgress(url)
        })
    }

    function syncProgress(url) {
        web.runJavaScript("window.hoshiReader?.calculateProgress()",
                          function (result) {
                              if (url === ReaderViewModel.chapterUrl && typeof result === "number")
                                  ReaderViewModel.updateChapterProgress(result)
                          })
    }

    // WebKit coordinator link policy: a matched spine link stays in the reader
    // and dismisses a lookup; every other navigation keeps its normal policy.
    function handleLink(url): bool {
        if (!ReaderViewModel.hasBook)
            return false
        page.linkFragmentPresent = ReaderLink.fragmentPresent(url)
        if (!ReaderViewModel.jumpToLink(url))
            return false
        if (lookupModel.hasResults)
            page.dismissLookup()
        return true
    }

    function jumpWithinChapter(fragment) {
        web.runJavaScript(ReaderLink.jumpScript(page.linkFragmentPresent, fragment))
    }

    // Re-applies the current chapter's cue ranges. The model's JSON is an
    // array literal, so it is inserted as an expression like the Swift reader
    // does; anything else is dropped rather than evaluated. The display of the
    // restored cue follows through restoreCompleted and activeCueChanged.
    function applySasayakiCues() {
        if (!ReaderViewModel.hasBook || !sasayaki.hasMatch)
            return
        var cues = sasayaki.applyCuesJson()
        if (cues.length === 0)
            return
        try {
            JSON.parse(cues)
        } catch (error) {
            return
        }
        web.runJavaScript("window.hoshiReader.applySasayakiCues(" + cues + ");")
    }

    function highlightSasayakiCue(cueId, reveal) {
        if (!ReaderViewModel.hasBook || !sasayaki.hasMatch)
            return
        if (cueId && cueId.length > 0) {
            const url = ReaderViewModel.chapterUrl
            web.runJavaScript("window.hoshiReader.highlightSasayakiCue("
                              + JSON.stringify(cueId) + ", " + JSON.stringify(reveal) + ")", function (result) {
                                  if (url === ReaderViewModel.chapterUrl && typeof result === "number")
                                      ReaderViewModel.updateChapterProgress(result)
                              })
        } else {
            web.runJavaScript("window.hoshiReader.clearSasayakiCue()")
        }
    }

    function openTool(tool) {
        if (tool === "gallery") {
            ReaderViewModel.loadGallery()
            activeTool = "gallery"
            return
        }
        if (tool === "sasayaki") {
            activeTool = "sasayaki"
            return
        }
        activeTool = activeTool === tool ? "" : tool
    }

    function closeTool() {
        activeTool = ""
    }

    // Called when a side panel's input gate flips. A panel still fading out
    // (opacity above zero) that is requested again drops its outgoing item
    // and loads a new one.
    function reloadPanelContent(panel, loader) {
        if (!panel.enabled || panel.opacity <= 0 || !loader.item)
            return
        loader.active = false
        loader.active = Qt.binding(() => panel.visible)
    }

    Component.onCompleted: {
        ReaderViewModel.setReaderActive(statisticsContextActive)
        ReaderViewModel.setDark(ThemeState.systemDark)
        if (!appearanceSettingsModel)
            refreshAppearanceSettings()
    }
    onStatisticsContextActiveChanged: ReaderViewModel.setReaderActive(statisticsContextActive)
    // A tool button never takes the keyboard, so a chapter that held it would
    // keep scrolling under the panel; the page's own key handling knows the
    // panel is open. A panel field that takes focus afterwards keeps it.
    onSidePanelOpenChanged: {
        if (sidePanelOpen && web.activeFocus)
            page.forceActiveFocus()
    }
    onReaderWindowActiveChanged: {
        if (readerWindowActive) {
            sasayakiSettings.reload()
            // Settings may have changed in the main window since the last visit.
            refreshAppearanceSettings()
        }
    }

    // ッツ auto sync: each book open runs one import-only sync, and an imported
    // result reloads the reader (ReaderViewModel.readerSyncFinished) and the
    // audiobook position this page owns. Every bookmark and playback position
    // write schedules the delayed upload while reading (scheduleAutoExport).
    Connections {
        target: ReaderViewModel

        function onBookChanged() {
            if (ReaderViewModel.hasBook)
                SyncSettingsViewModel.syncReaderOpen(ReaderViewModel.bookFolder)
        }
        function onBookmarkSaved() {
            SyncSettingsViewModel.readerBookmarkSaved(ReaderViewModel.bookFolder)
        }
        function onAudiobookReloadRequested() {
            sasayaki.reloadPlayback()
        }
    }

    Connections {
        target: SyncSettingsViewModel

        function onReaderSyncFinished(folder, imported) {
            ReaderViewModel.readerSyncFinished(folder, imported)
        }
    }

    SyncConflictDialog {
        active: SyncSettingsViewModel.hasConflict && SyncSettingsViewModel.conflictPlace === "reader"
            && SyncSettingsViewModel.conflictFolder === ReaderViewModel.bookFolder
        bookTitle: SyncSettingsViewModel.conflictTitle
        localProgress: SyncSettingsViewModel.conflictLocalProgress
        localDate: SyncSettingsViewModel.conflictLocalDate
        remoteProgress: SyncSettingsViewModel.conflictRemoteProgress
        remoteDate: SyncSettingsViewModel.conflictRemoteDate
        onKeepThisDevice: SyncSettingsViewModel.keepThisDevice()
        onUseOtherDevice: SyncSettingsViewModel.useOtherDevice()
        onDecideLater: SyncSettingsViewModel.decideLater()
    }

    // NativeReaderEscapeDismissal: Escape closes an open side panel even while
    // the web view holds focus, and does not close the reader.
    Shortcut {
        sequence: "Esc"
        context: Qt.WindowShortcut
        enabled: page.sidePanelOpen
        onActivated: page.closeTool()
    }

    // NativeReaderView.handleReaderToggleFocusModeShortcut: "f" toggles focus
    // mode; an open panel, lookup or focused text field keeps the key.
    Shortcut {
        sequence: "f"
        context: Qt.WindowShortcut
        enabled: !page.sidePanelOpen && !lookupModel.hasResults && !page.textInputHasFocus()
        onActivated: page.focusMode = !page.focusMode
    }

    Shortcut {
        sequences: ["Ctrl++", "Ctrl+="]
        enabled: page.fontSizeShortcutsEnabled
        onActivated: page.appearanceSettingsModel.stepFontSize(true)
    }

    Shortcut {
        sequence: "Ctrl+-"
        enabled: page.fontSizeShortcutsEnabled
        onActivated: page.appearanceSettingsModel.stepFontSize(false)
    }

    Shortcut {
        sequence: "Ctrl+0"
        enabled: page.fontSizeShortcutsEnabled
        onActivated: {}
    }

    Component {
        id: settingsComponent
        SettingsViewModel {}
    }

    Connections {
        target: ThemeState
        function onSystemDarkChanged() {
            ReaderViewModel.setDark(ThemeState.systemDark)
        }
    }

    Timer {
        interval: 1000
        repeat: true
        running: page.statisticsContextActive && ReaderViewModel.tracking
        onTriggered: ReaderViewModel.tickTracking()
    }

    Keys.onPressed: function (event) {
        if (sasayakiShortcuts.handleKey(event))
            return
        var forward = false
        var handled = true
        if (event.key === Qt.Key_Right || event.key === Qt.Key_Down
                || event.key === Qt.Key_Space || event.key === Qt.Key_PageDown) {
            forward = true
        } else if (event.key === Qt.Key_Left || event.key === Qt.Key_Up
                   || event.key === Qt.Key_PageUp) {
            forward = false
        } else if (event.key === Qt.Key_T && event.modifiers === Qt.NoModifier
                   && ReaderViewModel.statisticsEnabled && !page.sidePanelOpen
                   && page.activeTool === "") {
            ReaderViewModel.toggleTracking()
            event.accepted = true
            return
        } else if (event.key === Qt.Key_Escape) {
            if (lookupModel.hasResults) {
                dismissLookup()
            } else if (page.activeTool === "gallery") {
                gallery.handleEscape()
            } else if (page.sidePanelOpen) {
                page.closeTool()
            } else {
                ReaderViewModel.setReaderActive(false)
                backRequested()
            }
            event.accepted = true
            return
        } else {
            handled = false
        }
        if (handled && !page.sidePanelOpen && page.activeTool === "") {
            turnPage(forward)
            event.accepted = true
        } else if (handled) {
            event.accepted = true
        }
    }

    Connections {
        target: ReaderViewModel
        function onPageTurnRequested(direction) {
            page.turnPage(direction === "forward")
        }
        function onDocumentRestored(revealCue) {
            page.applySasayakiCues()
            sasayaki.restoreCompleted(ReaderViewModel.chapterIndex)
        }
        function onChapterTransitionStarted() {
            sasayaki.prepareTransition()
        }
        function onLookupRequested(text, sentence, anchor) {
            lookupSurface.selectionAnchor = anchor
            lookupSurface.captureCue()
            mining.setContext(sentence, ReaderViewModel.documentTitle, ReaderViewModel.coverUrl, ReaderViewModel.coverPath)
            lookupModel.lookup(text)
        }
        function onReaderTappedOutside() {
            if (lookupModel.hasResults)
                page.dismissLookup()
            else
                page.focusMode = !page.focusMode
        }
        function onChapterUrlChanged() {
            lookupModel.clear()
        }
        function onInternalLinkJumpRequested(fragment) {
            page.jumpWithinChapter(fragment)
        }
    }

    DictionaryPopupModel {
        id: lookupModel
        dark: Theme.dark
        background: Theme.popupBackground
        textColor: Theme.popupText

        onHtmlChanged: {
            if (hasResults)
                lookupSurface.showResults(html)
            else
                lookupSurface.clearResults()
        }
    }

    // PopupView.swift topToast belongs to the owning page, not the lookup frame.
    MiningViewModel {
        id: mining
    }

    // The mining model whose command ran last drives the toast.
    property MiningViewModel toastMining: mining

    AnkiMiningToast {
        status: page.toastMining.toastStatus
        message: page.toastMining.toastMessage
    }

    Component {
        id: stepMiningComponent

        MiningViewModel {
        }
    }

    SasayakiViewModel {
        id: sasayaki
    }

    SasayakiSettingsViewModel {
        id: sasayakiSettings
    }

    SasayakiShortcuts {
        id: sasayakiShortcuts
        surface: lookupSurface
        active: sasayakiSettings.enable && page.activeTool === ""
    }

    QtObject {
        id: readerBridge
        WebChannel.id: "readerBridge"

        function message(name: string, payload: string): void {
            if (name === "restoreFailed") {
                const failure = JSON.parse(payload)
                ReaderViewModel.revealAfterLoadFailure(failure.url)
            } else
                ReaderViewModel.message(name, payload)
        }
    }

    Connections {
        target: sasayaki
        function onActiveCueChanged(cueId, reveal) {
            page.highlightSasayakiCue(cueId, reveal)
        }
        function onMatchApplied() {
            page.applySasayakiCues()
        }
        function onPlaybackSaved() {
            if (ReaderViewModel.hasBook)
                SyncSettingsViewModel.readerPlaybackSaved(ReaderViewModel.bookFolder)
        }
    }

    FileDialog {
        id: openDialog
        title: qsTr("Open EPUB")
        nameFilters: [qsTr("EPUB books (*.epub)")]
        onAccepted: ReaderViewModel.importAndOpen(selectedFile)
    }

    Rectangle {
        anchors.fill: parent
        color: ReaderViewModel.hasBook ? ReaderViewModel.pageBackground
                                       : Theme.windowBackground
    }

    // NativeReaderView.injectReader's host fallback (asyncAfter 3 s): a
    // chapter whose script never reports is shown anyway.
    Timer {
        id: restoreWatchdog
        interval: 3000
        property string url: ""
        onTriggered: {
            if (!ReaderViewModel.restoring)
                return
            ReaderViewModel.revealAfterLoadFailure(url)
            if (!ReaderViewModel.restoring)
                web.runJavaScript("document.documentElement.setAttribute('data-niratan-restored', '')")
        }
    }

    WebEngineView {
        id: web
        objectName: "readerWeb"
        readonly property size viewportSize: Qt.size(Math.round(width), Math.round(height))
        onViewportSizeChanged: ReaderViewModel.setPageSize(viewportSize.width, viewportSize.height)
        anchors.fill: parent
        visible: ReaderViewModel.hasBook
        url: ReaderViewModel.chapterUrl
        backgroundColor: ReaderViewModel.pageBackground
        zoomFactor: 1.0
        onZoomFactorChanged: {
            if (zoomFactor !== 1.0)
                zoomFactor = 1.0
        }
        onLoadingChanged: function(request) {
            if (request.status === WebEngineView.LoadFailedStatus) {
                ReaderViewModel.revealAfterLoadFailure(request.url.toString())
            } else if (request.status === WebEngineView.LoadSucceededStatus) {
                restoreWatchdog.url = request.url.toString()
                restoreWatchdog.restart()
            }
        }
        onContextMenuRequested: function(request) {
            if (request.selectedText.length > 0) {
                request.accepted = true
                selectionMenu.popup()
            }
        }
        // The chapter is the one chapterUrl names: the view's own history (a
        // mouse back button, the web menu) must not load an earlier chapter
        // under the current restore token. Activated links follow handleLink.
        onNavigationRequested: function(request) {
            if (request.navigationType === WebEngineView.BackForwardNavigation) {
                request.reject()
                return
            }
            if (request.navigationType !== WebEngineView.LinkClickedNavigation)
                return
            if (page.handleLink(request.url))
                request.reject()
        }
        webChannel: WebChannel {
            id: channel
            registeredObjects: [readerBridge]
        }
    }

    // Handle modified wheel input before it reaches Chromium. The lookup
    // surface is separate and layered above the chapter and this handler.
    Item {
        anchors.fill: web
        visible: web.visible

        WheelHandler {
            enabled: page.appearanceSettingsModel !== null
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            acceptedModifiers: Qt.ControlModifier
            target: null
            onWheel: event => page.appearanceSettingsModel.adjustFontSizeFromWheel(event.angleDelta.y)
        }
    }

    Menu {
        id: selectionMenu
        MenuItem {
            text: qsTr("Copy")
            onTriggered: web.triggerWebAction(WebEngineView.Copy)
        }
        Menu {
            title: qsTr("Highlights")
            MenuItem { text: qsTr("Yellow"); onTriggered: page.createHighlight("yellow") }
            MenuItem { text: qsTr("Green"); onTriggered: page.createHighlight("green") }
            MenuItem { text: qsTr("Blue"); onTriggered: page.createHighlight("blue") }
            MenuItem { text: qsTr("Pink"); onTriggered: page.createHighlight("pink") }
            MenuItem { text: qsTr("Purple"); onTriggered: page.createHighlight("purple") }
        }
    }

    ReaderLookupSurface {
        id: lookupSurface
        objectName: "readerLookupSurface"
        popupModel: lookupModel
        miningModel: mining
        player: sasayaki
        z: 1
        visible: ReaderViewModel.hasBook && lookupModel.hasResults
        onDismissRequested: resume => page.dismissLookup(resume)
        // A nested step mines the selection's sentence with the book's title
        // and cover, as Swift's child popup does.
        stepMining: sentence => {
            const stepModel = stepMiningComponent.createObject(page) as MiningViewModel
            stepModel.setContext(sentence, ReaderViewModel.documentTitle, ReaderViewModel.coverUrl,
                                 ReaderViewModel.coverPath)
            return stepModel
        }
        releaseMining: stepModel => {
            if (page.toastMining === stepModel)
                page.toastMining = mining
            stepModel.destroy()
        }
        onCommandIssued: page.toastMining = lookupSurface.activeMining
    }

    ColumnLayout {
        anchors.centerIn: parent
        spacing: Theme.spacingMd
        visible: !ReaderViewModel.hasBook
        StyledLabel {
            Layout.alignment: Qt.AlignHCenter
            text: qsTr("Open an EPUB to start reading")
            secondary: true
        }
        FormButton {
            Layout.alignment: Qt.AlignHCenter
            text: qsTr("Open EPUB")
            sizeToLabel: true
            onClicked: openDialog.open()
        }
        StyledLabel {
            Layout.alignment: Qt.AlignHCenter
            visible: ReaderViewModel.error.length > 0
            text: ReaderViewModel.error
            secondary: true
            wrapMode: Text.WordWrap
        }
    }

    // isSidePanelOpen: the overlay covers the page, so a click closes the
    // panel and neither a click nor a wheel reaches the chapter. It sits below
    // the bottom controls and the panels, so their controls stay reachable.
    MouseArea {
        anchors.fill: parent
        visible: page.sidePanelOpen
        // Every button stops here, so a right click opens no web menu on the
        // chapter; only a left click is the dismissing tap.
        acceptedButtons: Qt.AllButtons
        onClicked: mouse => {
            if (mouse.button === Qt.LeftButton)
                page.closeTool()
        }
        onWheel: event => event.accepted = true
    }

    ReaderTopInfo {
        visible: !page.focusMode && (ReaderViewModel.showTitle
                                     || (ReaderViewModel.showProgressTop
                                         && ReaderViewModel.progressText.length > 0))
    }

    ReaderBottomControls {
        objectName: "readerBottomControls"
        anchors.fill: parent
        visible: !page.focusMode
        player: sasayaki
        sasayakiEnabled: sasayakiSettings.enable
        pausedByLookup: lookupSurface.wasPaused
        onToolRequested: tool => page.openTool(tool)
        onSasayakiToggleRequested: lookupSurface.togglePlayback()
    }

    ReaderSidePanel {
        id: leadingPanel
        objectName: "readerLeadingPanel"
        edge: Qt.LeftEdge
        width: Theme.readerGoToPanelWidth
        height: page.height - 2 * Theme.readerPanelInset
        y: Theme.readerPanelInset
        // x is the open position and the slide lives in the translate offset,
        // so a window resize never retargets the animation. A closing panel
        // keeps its content until it has faded and takes no input meanwhile.
        x: Theme.readerPanelInset
        opacity: page.leadingPanelRequested ? 1 : 0
        visible: page.leadingPanelRequested || opacity > 0
        enabled: page.leadingPanelRequested
        transform: Translate {
            x: page.leadingPanelRequested ? 0 : -(leadingPanel.width + Theme.readerPanelInset)
            Behavior on x {
                NumberAnimation {
                    duration: Theme.motionSlow
                    easing.type: Theme.easingEmphasis
                }
            }
        }

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.motionFast
                easing.type: Theme.easingStandard
            }
        }

        // A reopen during the exit starts from fresh content, as a new sheet
        // does on the Mac, instead of reusing the outgoing item's state.
        onEnabledChanged: page.reloadPanelContent(leadingPanel, leadingContent)

        Loader {
            id: leadingContent
            anchors.fill: parent
            active: leadingPanel.visible
            sourceComponent: goToComponent
        }
    }

    ReaderSidePanel {
        id: trailingPanel
        objectName: "readerTrailingPanel"
        edge: Qt.RightEdge
        width: Theme.readerSidePanelWidth(page.width)
        height: page.height - 2 * Theme.readerPanelInset
        y: Theme.readerPanelInset
        // Same shape as leadingPanel. shownTool keeps the last trailing tool
        // so the closing panel slides out with the content it had.
        property string shownTool: ""
        x: page.width - Theme.readerPanelInset - width
        opacity: page.trailingPanelRequested ? 1 : 0
        visible: page.trailingPanelRequested || opacity > 0
        enabled: page.trailingPanelRequested
        transform: Translate {
            x: page.trailingPanelRequested ? 0 : trailingPanel.width + Theme.readerPanelInset
            Behavior on x {
                NumberAnimation {
                    duration: Theme.motionSlow
                    easing.type: Theme.easingEmphasis
                }
            }
        }

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.motionFast
                easing.type: Theme.easingStandard
            }
        }

        Connections {
            target: page
            function onActiveToolChanged() {
                if (page.trailingPanelRequested)
                    trailingPanel.shownTool = page.activeTool
            }
        }

        onEnabledChanged: page.reloadPanelContent(trailingPanel, trailingContent)

        Loader {
            id: trailingContent
            anchors.fill: parent
            active: trailingPanel.visible
            sourceComponent: trailingPanel.shownTool === "appearance" ? appearanceComponent
                           : trailingPanel.shownTool === "statistics" ? statisticsComponent
                           : sasayakiComponent
        }
    }

    ReaderGallery {
        id: gallery
        anchors.fill: parent
        opened: page.activeTool === "gallery"
        onCloseRequested: page.closeTool()
    }

    component GoToPanel: ReaderGoToPanel {
        anchors.fill: parent
        onCloseRequested: page.closeTool()
    }

    component AppearancePanel: ReaderAppearancePanel {
        anchors.fill: parent
        settingsModel: page.appearanceSettingsModel
        onCloseRequested: page.closeTool()
    }

    component StatisticsPanel: ReaderStatisticsInspector {
        anchors.fill: parent
        onCloseRequested: page.closeTool()
    }

    component SasayakiInspector: SasayakiPanel {
        anchors.fill: parent
        opened: page.activeTool === "sasayaki"
        player: sasayaki
        onCloseRequested: page.closeTool()
    }

    Component { id: goToComponent; GoToPanel {} }
    Component { id: appearanceComponent; AppearancePanel {} }
    Component { id: statisticsComponent; StatisticsPanel {} }
    Component { id: sasayakiComponent; SasayakiInspector {} }
}
