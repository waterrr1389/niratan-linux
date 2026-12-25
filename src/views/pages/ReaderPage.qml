// SPDX-License-Identifier: GPL-3.0-or-later
//
// The page owns the single active tool. A click outside an open side panel
// closes only the panel, so focus mode stays off. Escape closes the topmost
// surface wherever the keyboard is (handleEscape); whatever closes, the page
// takes the keyboard back for its own keys.
//
// ッツ auto sync runs on book open, 30 s after reading saves a position (the
// reader's scheduleAutoExport) and on window close through
// SyncSettingsViewModel; an imported result reloads the reader and the
// audiobook position. A reading progress conflict found when the book opens
// asks over the page in SyncConflictDialog. A matching same-spine link runs in
// the open document and reports its progress back as a programmatic
// destination.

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
    // The window's title strip over the page's top, with the window buttons
    // at its trailing end: the trailing overlays start below it.
    readonly property real titleBarRoom: (Window.window as ChromeWindow)?.titleBarRoom ?? 0
    property SettingsViewModel appearanceSettingsModel
    // Where the Go to panel reopens in this book: its tab, Chapters at first,
    // and its last search.
    property int goToTab: 1
    property string goToQuery: ""
    // A QString fragment reaches QML as "" whether the link omitted it or
    // ended with '#', so the page keeps the activated link's own presence.
    property bool linkFragmentPresent: false

    readonly property bool readerWindowActive: Window.window ? Window.window.active : true
    readonly property bool leadingPanelRequested: activeTool === "goTo"
    readonly property bool trailingPanelRequested: activeTool === "appearance"
                                                   || activeTool === "statistics"
                                                   || activeTool === "sasayaki"
    // What the controls and panels are glass over.
    readonly property Item backdrop: web.visible ? web : null
    // What the window's own buttons lie over: the chapter, unless the Gallery
    // covers it.
    readonly property Item cornerBackdrop: activeTool === "gallery" ? gallery.surface : backdrop
    readonly property bool sidePanelOpen: leadingPanelRequested || trailingPanelRequested
    // Every tool but Statistics covers the reader.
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

    // The focus-mode key is a plain key, so a focused text field (a dialog's or
    // the Go to panel's) owns it instead.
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
        page.clearLookup()
        web.runJavaScript("window.hoshiSelection?.clearSelection()")
    }

    // A closed card takes no keys, so one that held the keyboard returns it.
    function clearLookup() {
        const held = page.lookupHasFocus()
        lookupModel.clear()
        if (held)
            page.forceActiveFocus()
    }

    // Closes the topmost surface, and the reader once none is open.
    function handleEscape() {
        if (lookupModel.hasResults) {
            page.dismissLookup()
        } else if (page.activeTool === "gallery") {
            gallery.handleEscape()
        } else if (page.sidePanelOpen) {
            page.closeTool()
        } else {
            ReaderViewModel.setReaderActive(false)
            page.backRequested()
        }
    }

    // A lookup's own pause ends with the window too.
    function pauseAudiobook() {
        page.dismissLookup(false)
        if (sasayaki.playing)
            sasayaki.pause()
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
            // At a limit nothing moved, and the model has set the position.
            if (result !== "limit" && url === ReaderViewModel.chapterUrl)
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

    // Runs after the view has finished refusing the link: opening a chapter
    // changes the view's url, which it does not survive from inside its own
    // navigation request. A link to nothing in the book does nothing.
    function followLink(url) {
        if (!page.handleLink(url) && /^https?:/i.test(url.toString()))
            Qt.openUrlExternally(url)
    }

    // A matched spine link stays in the reader and dismisses a lookup.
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

    // Re-applies the current chapter's cue ranges; the model builds the
    // script and gives none without a book or a match. The display of the
    // restored cue follows through restoreCompleted and activeCueChanged.
    function applySasayakiCues() {
        const script = sasayaki.applyCuesScript()
        if (script.length > 0)
            web.runJavaScript(script)
    }

    // Highlights the cue, revealing it when asked, or clears the highlight for
    // an empty id. A reveal that scrolled reports the chapter progress, kept
    // only while the same chapter is shown; the clear script reports nothing.
    function highlightSasayakiCue(cueId, reveal) {
        const script = sasayaki.highlightCueScript(cueId ?? "", reveal === true)
        if (script.length === 0)
            return
        const url = ReaderViewModel.chapterUrl
        web.runJavaScript(script, function (result) {
            if (url === ReaderViewModel.chapterUrl && typeof result === "number")
                ReaderViewModel.updateChapterProgress(result)
        })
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
    // The tool's own fields and buttons may have held the keyboard.
    onActiveToolChanged: {
        if (page.activeTool === "")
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
            page.goToTab = 1
            page.goToQuery = ""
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

    // A shortcut, because a web view with the keyboard keeps Escape to itself.
    // An open dialog or menu blocks it and takes Escape first.
    Shortcut {
        sequence: "Esc"
        context: Qt.WindowShortcut
        enabled: page.visible
        onActivated: page.handleEscape()
    }

    // "f" toggles focus mode; an open panel, lookup or focused text field keeps
    // the key.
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
            lookupSurface.captureCue()
            mining.setContext(sentence, ReaderViewModel.documentTitle, ReaderViewModel.coverUrl, ReaderViewModel.coverPath)
            lookupModel.lookup(text)
            // Without entries an open card closes where it is.
            if (lookupModel.hasResults) {
                lookupSurface.selectionAnchor = anchor
                web.runJavaScript("window.hoshiSelection?.highlightSelection("
                                  + Array.from(lookupModel.matchedText).length + ")")
            }
        }
        function onReaderTappedOutside() {
            if (lookupModel.hasResults)
                page.dismissLookup()
            else
                page.focusMode = !page.focusMode
        }
        function onLinkActivated(url) {
            page.followLink(url)
        }
        function onChapterUrlChanged() {
            page.clearLookup()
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
        accent: Theme.popupAccent

        onHtmlChanged: {
            if (hasResults)
                lookupSurface.showResults(html)
            else
                lookupSurface.clearResults()
        }
    }

    // The toast belongs to the owning page, not the lookup frame.
    MiningViewModel {
        id: mining
    }

    // The mining model whose command ran last drives the toast.
    property MiningViewModel toastMining: mining

    AnkiMiningToast {
        backdrop: page.backdrop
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

    // Host fallback: a chapter whose script never reports is shown anyway.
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
            // The web view's own menu offers Back and Reload, which would
            // leave the chapter chapterUrl names.
            request.accepted = true
            if (request.selectedText.length > 0)
                selectionMenu.popup()
        }
        // The chapter is the one chapterUrl names: the view's own history (a
        // mouse back button, the web menu) must not load an earlier chapter
        // under the current restore token. No activated link loads here.
        onNavigationRequested: function(request) {
            if (request.navigationType === WebEngineView.BackForwardNavigation) {
                request.reject()
                return
            }
            if (request.navigationType !== WebEngineView.LinkClickedNavigation)
                return
            const url = request.url
            request.reject()
            Qt.callLater(page.followLink, url)
        }
        // A link meant for a new window, by its target or a middle click.
        onNewWindowRequested: function(request) {
            if (request.userInitiated)
                Qt.callLater(page.followLink, request.requestedUrl)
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

    // The window's title strip: above the chapter, beneath every overlay, so it
    // only takes presses that would reach the chapter.
    TitleBarArea {
        width: page.width
        height: Theme.windowTitleBarHeight
    }

    GlassMenu {
        id: selectionMenu
        MenuItem {
            text: qsTr("Copy")
            onTriggered: web.triggerWebAction(WebEngineView.Copy)
        }
        GlassMenu {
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
        shown: ReaderViewModel.hasBook && lookupModel.hasResults
        onDismissRequested: resume => page.dismissLookup(resume)
        // A nested step mines the selection's sentence with the book's title
        // and cover.
        stepMining: sentence => {
            const stepModel = stepMiningComponent.createObject(page) as MiningViewModel
            stepModel.setContext(sentence, ReaderViewModel.documentTitle, ReaderViewModel.coverUrl,
                                 ReaderViewModel.coverPath)
            return stepModel
        }
        releaseMining: stepModel => {
            if (page.toastMining === stepModel)
                page.toastMining = mining
            // A mine still in flight toasts on the page's own model.
            stepModel.setFeedbackTarget(mining)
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
            text: ReaderViewModel.importing ? qsTr("Opening…") : qsTr("Open EPUB")
            enabled: !ReaderViewModel.importing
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

    // A click beside an open side panel closes it. The shield sits below the
    // bottom controls and the panels, so their controls stay reachable, and
    // keeps every button, the wheel and a Shift-hover lookup off the chapter.
    InputShield {
        visible: page.sidePanelOpen
        onClicked: mouse => {
            if (mouse.button === Qt.LeftButton)
                page.closeTool()
        }
    }

    ReaderTopInfo {
        backdrop: page.backdrop
        shown: !page.focusMode && (ReaderViewModel.showTitle
                                     || (ReaderViewModel.showProgressTop
                                         && ReaderViewModel.progressText.length > 0))
    }

    ReaderBottomControls {
        backdrop: page.backdrop
        objectName: "readerBottomControls"
        anchors.fill: parent
        shown: !page.focusMode
        activeTool: page.activeTool
        player: sasayaki
        sasayakiEnabled: sasayakiSettings.enable
        pausedByLookup: lookupSurface.wasPaused
        onToolRequested: tool => page.openTool(tool)
        onSasayakiToggleRequested: lookupSurface.togglePlayback()
    }

    ReaderSidePanel {
        id: leadingPanel
        backdrop: page.backdrop
        objectName: "readerLeadingPanel"
        edge: Qt.LeftEdge
        width: Theme.readerGoToPanelWidth
        x: Theme.readerPanelInset
        open: page.leadingPanelRequested

        // A reopen during the exit starts from fresh content instead of reusing
        // the outgoing item's state.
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
        backdrop: page.backdrop
        objectName: "readerTrailingPanel"
        edge: Qt.RightEdge
        width: Theme.readerSidePanelWidth(page.width)
        // shownTool keeps the last trailing tool so the closing panel slides
        // out with the content it had.
        property string shownTool: ""
        x: page.width - Theme.readerPanelInset - width
        open: page.trailingPanelRequested
        topInset: page.titleBarRoom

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
        topInset: page.titleBarRoom
        onCloseRequested: page.closeTool()
    }

    SecondClickShield {
        z: 101 // over the gallery
        open: page.sidePanelOpen || page.activeTool === "gallery" || lookupModel.hasResults
    }

    component GoToPanel: ReaderGoToPanel {
        anchors.fill: parent
        selectedTab: page.goToTab
        query: page.goToQuery
        onTabActivated: index => page.goToTab = index
        onQuerySubmitted: query => page.goToQuery = query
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
