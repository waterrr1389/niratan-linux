// SPDX-License-Identifier: GPL-3.0-or-later
//
// The application shell: a 240-wide section sidebar beside the selected
// detail, following NativeMac/NativeMacRootView.swift `rootContent` and
// NativeMac/NativeMacDetailView.swift `body`. The window opens at 960x640
// (minimum 900x620) and its title is the selected section's title.
//
// The window is a frameless ChromeWindow whose toolbar row is the title bar:
// the row's empty space moves the window and a double click toggles
// maximised; a TitleBarArea beneath the pages takes the presses no control in
// the row takes. The window buttons sit at the row's trailing end and the
// pages' trailing toolbar content leaves room for them
// (`toolbarTrailingInset`). NIRATAN_SYSTEM_TITLEBAR restores the desktop's
// title bar.
// The sidebar runs the full height with the sidebar toggle in its top row; the
// toggle collapses the sidebar to width 0 and restores it to 240. While it is
// collapsed the toggle floats at the detail's leading edge, and every page,
// which draws its own toolbar row, leaves room for it (`toolbarInset`).
// Collapse and expand move on a spring (the column's width, the sidebar
// sliding with its edge, the toolbar inset), and a section change fades the
// new page in with a small rise; the state behind both changes at once.
//
// Sections: Home (the dashboard the window opens on), Bookshelf, Dictionary,
// Video and Settings. Home shows HomePage and Bookshelf LibraryPage, each in
// a SectionStack that pushes the statistics page with a back that returns to
// the section. Home's link to the statistics setting opens Settings on its
// Statistics form. Dictionary hides its back control. Settings draws its own
// toolbar and source list. Video shows VideoLibraryPage only; opening a video
// shows or raises the single VideoWindow, which holds PlayerPage. The main
// window draws no player controls and stays independent of that window.
//
// The reader is not a section: opening a book opens or raises the single
// ReaderWindow after ReaderViewModel.openBook succeeds.
//
// Start-up order: ReaderWindow and VideoWindow hold web views, and the first
// web view or web profile access starts Chromium, which costs more than the
// bookshelf. Neither window exists at start. A moment after this window's
// first frame (warmUpDelay), once the covers that finish decoding after it
// are drawn, the shell warms up in three steps, each on its own pass of the
// event loop so input and frames run between them: the web profile, the
// reader window, the video window. Each window is created whole: Qt cannot
// destroy a web view whose creation was spread over frames and not finished,
// which an incubating window meets when the application quits. A use that
// comes earlier (opening a book or a video, the Dictionary section) sets up
// the profile and creates the window it needs at once, so the request is
// handled in full. Settings changes reach only a created video window; a
// window created later reads the current settings.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Niratan

ChromeWindow {
    id: window

    visible: true
    width: Theme.windowDefaultWidth
    height: Theme.windowDefaultHeight
    minimumWidth: Theme.windowMinimumWidth
    minimumHeight: Theme.windowMinimumHeight
    title: window.sectionTitles[window.sectionIndex]
    surfaceColor: Theme.windowBackground

    // The sidebar's sections, in its order.
    readonly property int homeSection: 0
    readonly property int bookshelfSection: 1
    readonly property int dictionarySection: 2
    readonly property int videoSection: 3
    readonly property int settingsSection: 4

    property int sectionIndex: window.homeSection
    property bool sidebarVisible: true
    property int bookshelfDepth: 1
    // Counts reader window closes, so the bookshelf reloads its progress the
    // way Swift's readerWindowProgressDidChange makes it call loadBooks().
    property int readerCloses: 0

    readonly property int toolbarHeight: Theme.sourceListToolbarHeight
    // How far the sidebar column is open, 0 to 1; it follows sidebarVisible
    // on a spring, and the column's width, the pages' toolbar inset and the
    // floating toggle are drawn from it. Pixels only: sidebarVisible is the
    // state.
    property real sidebarOpen: 1
    Spring on sidebarOpen {
        to: window.sidebarVisible ? 1 : 0
        preset: Spring.Smooth
    }
    // The room a page's toolbar row leaves for the floating toggle.
    readonly property real toolbarInset: Theme.shellCollapsedToolbarInset * (1 - window.sidebarOpen)
    // The room a page's toolbar row leaves at its trailing end for the window
    // buttons, none while the desktop draws the title bar.
    readonly property real toolbarTrailingInset: window.customChrome
        ? windowButtons.implicitWidth + Theme.libraryToolbarInset + Theme.spacingSm : 0
    readonly property var sectionTitles: [
        qsTr("Home"),
        qsTr("Bookshelf"),
        qsTr("Dictionary"),
        qsTr("Video"),
        qsTr("Settings")
    ]

    // The reader model loads and watches the active profile's settings and
    // resolves UserConfig.preferredColorScheme from them.
    Binding {
        target: ThemeState
        property: "uiTheme"
        value: ReaderViewModel.interfaceTheme
    }

    // Settings is created on its first visit and then kept, hidden and
    // disabled, while another section shows; see SettingsPage.
    property bool settingsVisited: false
    // The rail entry the next entry into Settings opens on; undefined opens
    // Appearance.
    property var settingsEntry: undefined

    function showSettingsIfSelected() {
        const settings = settingsLoader.item as SettingsPage
        if (window.sectionIndex !== window.settingsSection) {
            settings?.leave()
            return
        }
        window.settingsVisited = true
        if (settings) {
            settings.enter(window.settingsEntry)
            window.settingsEntry = undefined
        }
    }

    // Selects Settings opened on its Statistics form, for Home's link to the
    // statistics setting.
    function showStatisticsSettings() {
        // The page is created now, if this is the first visit, so its entry
        // names can be read.
        window.settingsVisited = true
        window.settingsEntry = (settingsLoader.item as SettingsPage).statisticsSection
        if (window.sectionIndex === window.settingsSection)
            window.showSettingsIfSelected()
        else
            window.sectionIndex = window.settingsSection
    }

    // A section change replays the detail's entrance (sectionStage); the
    // section the window opens on is at rest on the first frame.
    property bool sectionEntrances: false

    onSectionIndexChanged: {
        window.showSettingsIfSelected()
        if (window.sectionEntrances)
            sectionSpring.reset(0)
    }
    Component.onCompleted: {
        window.showSettingsIfSelected()
        window.sectionEntrances = true
    }

    function openReader(folder) {
        // The page must exist before the book opens: it starts the open sync
        // and the statistics context from the model's signals.
        const readerWindow = window.requireReaderWindow()
        if (!readerWindow || !ReaderViewModel.openBook(folder))
            return
        readerWindow.show()
        readerWindow.raise()
        readerWindow.requestActivate()
    }

    // The reader and video windows, created now if the warm-up has not done
    // so yet.
    function requireReaderWindow(): ReaderWindow {
        WebProfileSetup.prepare()
        readerLoader.active = true
        return readerLoader.item as ReaderWindow
    }

    function requireVideoWindow(): VideoWindow {
        WebProfileSetup.prepare()
        videoLoader.active = true
        return videoLoader.item as VideoWindow
    }

    // A detail page that holds a web view needs the profile before it loads.
    function webDetail(component: Component): Component {
        WebProfileSetup.prepare()
        return component
    }

    // Set when the first frame schedules the warm-up; a shell created with it
    // set never warms up on its own.
    property bool webWarmUpStarted: false

    function warmUpProfile() {
        WebProfileSetup.prepare()
        Qt.callLater(window.warmUpReader)
    }

    function warmUpReader() {
        window.requireReaderWindow()
        Qt.callLater(window.warmUpVideo)
    }

    function warmUpVideo() {
        window.requireVideoWindow()
    }

    // The first frame shows the shelf without the covers still decoding off
    // the GUI thread. A warm-up step holds the event loop, so the first one
    // waits until they have been drawn.
    Timer {
        id: warmUpDelay

        interval: 250
        onTriggered: window.warmUpProfile()
    }

    Connections {
        target: window
        enabled: !window.webWarmUpStarted

        function onFrameSwapped() {
            window.webWarmUpStarted = true
            warmUpDelay.start()
        }
    }

    // The toolbar row's empty space, beneath every page.
    TitleBarArea {
        width: parent.width
        height: window.toolbarHeight
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // The column narrows and widens with sidebarOpen while the sidebar
        // keeps its full width and slides out with the trailing edge, so no
        // row squeezes. A closing sidebar takes no input and drops keyboard
        // focus at once (enabled), and is hidden once fully closed.
        Item {
            id: sidebarColumn

            Layout.preferredWidth: Math.max(0, Theme.shellSidebarWidth * window.sidebarOpen)
            Layout.fillHeight: true
            visible: window.sidebarVisible || width > 0
            clip: window.sidebarOpen < 1

            Sidebar {
                id: sidebar

                x: sidebarColumn.width - width
                width: Theme.shellSidebarWidth
                height: parent.height
                enabled: window.sidebarVisible
                selected: window.sectionIndex
                Component.onCompleted: sidebar.forceActiveFocus()
                onSectionSelected: function (index) {
                    window.sectionIndex = index
                }
                onToggleRequested: window.sidebarVisible = false
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            // The selected section's page, fading in and rising by
            // shellSectionRise on each section change: one progress for the
            // detail and the kept Settings page alike. The rise is a
            // transform, so no layout reads a moving value.
            Item {
                id: sectionStage

                property real entrance: 1
                Spring on entrance {
                    id: sectionSpring

                    to: 1
                    preset: Spring.Smooth
                }

                anchors.fill: parent
                opacity: sectionStage.entrance
                transform: Translate {
                    y: Theme.shellSectionRise * (1 - sectionStage.entrance)
                }

                Loader {
                    id: detailLoader

                    anchors.fill: parent
                    sourceComponent: window.sectionIndex === window.homeSection ? homeDetail
                        : window.sectionIndex === window.bookshelfSection ? bookshelfDetail
                        : window.sectionIndex === window.dictionarySection
                          ? window.webDetail(dictionaryDetail)
                        : window.sectionIndex === window.videoSection ? videoDetail
                        : null
                }

                Loader {
                    id: settingsLoader

                    anchors.fill: parent
                    active: window.settingsVisited
                    visible: window.sectionIndex === window.settingsSection
                    enabled: visible
                    sourceComponent: settingsDetail
                }
            }

            Connections {
                target: settingsLoader.item

                function onVideoSettingsChanged() {
                    (videoLoader.item as VideoWindow)?.reloadVideoSettings()
                }
            }

            // Shown once the column has closed to under a pixel (the spring's
            // invisible tail does not hold it back), fading in; hidden at once
            // on expand, when the in-column toggle slides in at the same place.
            ToolbarButton {
                readonly property bool shown: !window.sidebarVisible && sidebarColumn.width < 1

                x: Theme.sourceListTitleTrailing
                y: (window.toolbarHeight - height) / 2
                visible: shown
                opacity: shown ? 1 : 0
                Behavior on opacity {
                    NumberAnimation {
                        duration: Theme.motionFast
                    }
                }
                symbol: "sidebar.leading"
                help: qsTr("Toggle Sidebar")
                onClicked: window.sidebarVisible = true
            }
        }
    }

    // At the toolbar row's trailing end, above every page, as far in as the
    // library's toolbar groups; they firm up while the pointer is over the
    // row.
    WindowButtons {
        id: windowButtons

        z: 2
        anchors.right: parent.right
        anchors.rightMargin: Theme.libraryToolbarInset
        y: (window.toolbarHeight - height) / 2
        hoverHeight: window.toolbarHeight
    }

    Loader {
        id: readerLoader

        active: false

        sourceComponent: Component {
            ReaderWindow {
                id: readerWindow

                onVisibleChanged: {
                    if (!readerWindow.visible)
                        ++window.readerCloses
                }
            }
        }
    }

    Loader {
        id: videoLoader

        active: false

        sourceComponent: Component {
            VideoWindow {
                ownerWindow: window
            }
        }
    }

    Component {
        id: homeDetail

        SectionStack {
            id: homeStack

            toolbarInset: window.toolbarInset
            toolbarTrailingInset: window.toolbarTrailingInset
            initialItem: HomePage {
                toolbarInset: window.toolbarInset
                toolbarTrailingInset: window.toolbarTrailingInset
                readerCloses: window.readerCloses
                playerWindow: videoLoader.item
                onBookOpened: function (folder) {
                    window.openReader(folder)
                }
                onVideoOpened: function (url, subtitleUrl, fromBeginning) {
                    window.requireVideoWindow()?.openVideo(url, subtitleUrl, fromBeginning)
                }
                onStatisticsRequested: homeStack.pushStatistics()
                onSettingsRequested: window.showStatisticsSettings()
            }
        }
    }

    Component {
        id: bookshelfDetail

        SectionStack {
            id: bookshelfStack

            toolbarInset: window.toolbarInset
            toolbarTrailingInset: window.toolbarTrailingInset
            onDepthChanged: window.bookshelfDepth = bookshelfStack.depth
            Component.onDestruction: window.bookshelfDepth = 1

            initialItem: LibraryPage {
                toolbarInset: window.toolbarInset
                toolbarTrailingInset: window.toolbarTrailingInset
                readerCloses: window.readerCloses
                onBookOpened: function (folder) {
                    window.openReader(folder)
                }
                onStatisticsRequested: bookshelfStack.pushStatistics()
            }
        }
    }

    Component {
        id: dictionaryDetail

        DictionaryPage {
            toolbarInset: window.toolbarInset
            toolbarTrailingInset: window.toolbarTrailingInset
        }
    }

    Component {
        id: videoDetail

        VideoLibraryPage {
            toolbarInset: window.toolbarInset
            toolbarTrailingInset: window.toolbarTrailingInset
            playerWindow: videoLoader.item
            onVideoOpened: function (url, subtitleUrl, fromBeginning) {
                window.requireVideoWindow()?.openVideo(url, subtitleUrl, fromBeginning)
            }
        }
    }

    Component {
        id: settingsDetail

        SettingsPage {
            toolbarInset: window.toolbarInset
        }
    }
}
