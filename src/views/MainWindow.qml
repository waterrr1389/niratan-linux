// SPDX-License-Identifier: GPL-3.0-or-later
//
// The frameless window's toolbar row is the title bar: its empty space moves the
// window and a double click toggles maximised. NIRATAN_SYSTEM_TITLEBAR restores
// the desktop's title bar. Each page draws its own toolbar row and leaves room for
// the floating sidebar toggle (`toolbarInset`) and the window buttons
// (`toolbarTrailingInset`).
//
// Start-up order: ReaderWindow and VideoWindow hold web views, and the first
// web view or web profile access starts Chromium, which costs more than the
// bookshelf. Neither window exists at start. Once this window has drawn its
// first frame, the shell warms up in three steps: the web profile, the reader
// window, the video window. Each step holds the event loop, so it runs only
// after the shell has been at rest for warmUpTimer's interval: past Home's
// entrance, with the covers that finish decoding after it drawn, and never
// during a section change, which holds the next step back until it settles.
// Each window is created whole: Qt cannot destroy a web view whose creation
// was spread over frames and not finished, which an incubating window meets
// when the application quits. A use that comes earlier (opening a book or a
// video) sets up the profile and creates the window it needs at once, so the
// request is handled in full. The Dictionary section needs no profile until it
// shows results. Settings changes reach only a created video window; a window
// created later reads the current settings.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Niratan

ChromeWindow {
    id: window

    // It opens as large as it last closed. The size is read once: the window's
    // later sizes are the user's.
    readonly property size openingSize: MainWindowMemory.size(
        window, Qt.size(Theme.windowDefaultWidth, Theme.windowDefaultHeight),
        Qt.size(Theme.windowMinimumWidth, Theme.windowMinimumHeight))
    readonly property bool openingMaximized: MainWindowMemory.maximized()
    // Its size while windowed, which a maximised window returns to. A change to
    // or from maximised reports the state before the size.
    property size normalSize: window.openingSize
    property bool lastMaximized: window.openingMaximized

    visible: true
    visibility: window.openingMaximized ? Window.Maximized : Window.Windowed
    width: window.openingSize.width
    height: window.openingSize.height
    minimumWidth: Theme.windowMinimumWidth
    minimumHeight: Theme.windowMinimumHeight
    title: window.sectionTitles[window.sectionIndex]
    surfaceColor: Theme.windowBackground
    titleBarHeight: window.toolbarHeight

    function keepNormalSize() {
        if (window.visibility === Window.Windowed)
            window.normalSize = Qt.size(window.width, window.height)
    }

    onWidthChanged: window.keepNormalSize()
    onHeightChanged: window.keepNormalSize()
    onVisibilityChanged: visibility => {
        if (visibility === Window.Maximized || visibility === Window.Windowed)
            window.lastMaximized = visibility === Window.Maximized
    }

    // The sidebar's sections, in its order.
    readonly property int homeSection: 0
    readonly property int bookshelfSection: 1
    readonly property int dictionarySection: 2
    readonly property int videoSection: 3
    readonly property int settingsSection: 4

    property int sectionIndex: window.homeSection
    property bool sidebarVisible: true
    property int bookshelfDepth: 1
    // Counts reader window closes, so the bookshelf reloads its progress.
    property int readerCloses: 0

    readonly property int toolbarHeight: Theme.sourceListToolbarHeight
    // How far the sidebar column is open, 0 to 1; it follows sidebarVisible
    // on a spring, and the column's width, the pages' toolbar inset and the
    // floating toggle are drawn from it. Pixels only: sidebarVisible is the
    // state. Snappy, as every panel: a softer settle reads as lag at this
    // size.
    property real sidebarOpen: 1
    Spring on sidebarOpen {
        id: sidebarSpring

        to: window.sidebarVisible ? 1 : 0
        preset: Spring.Snappy
    }
    // The pages' width once the sidebar rests. A page picks its arrangement by
    // it, so the arrangement changes once, as the sidebar starts to move,
    // instead of when the moving width happens to pass a breakpoint.
    readonly property real pageRestingWidth: shellRow.width
        - (window.sidebarVisible ? Theme.shellSidebarWidth : 0)
    // The room a page's toolbar row leaves for the floating toggle.
    readonly property real toolbarInset: Theme.shellCollapsedToolbarInset * (1 - window.sidebarOpen)
    // The room a page's toolbar row leaves at its trailing end for the window
    // buttons, none while the desktop draws the title bar.
    readonly property real toolbarTrailingInset: window.customChrome
        ? windowButtons.implicitWidth + Theme.libraryToolbarInset + Theme.spacingSm : 0
    // What scrolls beneath the window buttons on the page that shows.
    readonly property Item pageBackdrop:
        ((detailLoader.item as SectionStack)?.currentItem as LibraryPage)?.toolbarBackdrop
        ?? (detailLoader.item as VideoLibraryPage)?.toolbarBackdrop ?? null
    readonly property var sectionTitles: [
        qsTr("Home"),
        qsTr("Bookshelf"),
        qsTr("Dictionary"),
        qsTr("Video"),
        qsTr("Settings")
    ]

    // The reader model loads and watches the active profile's settings and
    // resolves the preferred colour scheme from them.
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

    // Selects Settings opened on one of its forms, named by the page's property
    // for it.
    function showSettings(section: string) {
        // The page is created now, if this is the first visit, so its entry
        // names can be read.
        window.settingsVisited = true
        window.settingsEntry = (settingsLoader.item as SettingsPage)[section]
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

    // The reader and the player are windows of their own on the desktop, beside
    // this one rather than tied above it. The application ends with its last
    // window, so closing this one closes them, each saving its place.
    onClosing: {
        MainWindowMemory.store(window.normalSize, window.lastMaximized)
        for (const other of [readerLoader.item, videoLoader.item]) {
            if (other?.visible)
                other.close()
        }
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

    // The warm-up's next step; a shell created with warmsUp false waits until
    // it is set.
    property bool warmsUp: true
    property int warmUpStep: 0
    property bool firstFrameShown: false
    // Set by Home while its cards' entrance plays.
    property bool homeEntering: false
    // Whether nothing moves that a held event loop would freeze halfway.
    readonly property bool atRest: window.firstFrameShown && !window.homeEntering
                                   && !sectionSpring.running && !sidebarSpring.running

    // Motion restarts the wait.
    Timer {
        id: warmUpTimer

        interval: 250
        repeat: true
        running: window.warmsUp && window.atRest && window.warmUpStep < 3
        onTriggered: {
            switch (window.warmUpStep++) {
            case 0:
                WebProfileSetup.prepare()
                break
            case 1:
                window.requireReaderWindow()
                break
            case 2:
                window.requireVideoWindow()
                break
            }
        }
    }

    Connections {
        target: window
        enabled: !window.firstFrameShown

        function onFrameSwapped() {
            window.firstFrameShown = true
            WebProfileSetup.preload()
        }
    }

    // The toolbar row's empty space, beneath every page.
    TitleBarArea {
        width: parent.width
        height: window.titleBarHeight
    }

    RowLayout {
        id: shellRow

        anchors.fill: parent
        spacing: 0

        // The column narrows and widens with sidebarOpen while the sidebar
        // keeps its full width and slides out with the trailing edge, so no
        // row squeezes. A closing sidebar takes no input and drops keyboard
        // focus at once (enabled), and is hidden once fully closed. The width
        // is in whole pixels: the layout rounds the page's place up, so a
        // fraction would part the two and hold the page a pixel off until the
        // spring rests.
        Item {
            id: sidebarColumn

            Layout.preferredWidth: Math.max(0, Math.round(Theme.shellSidebarWidth * window.sidebarOpen))
            Layout.fillHeight: true
            visible: window.sidebarVisible || width > 0
            clip: width < Theme.shellSidebarWidth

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
                // A clicked section shows its own page, not the Statistics
                // over it, and the Dictionary is there to type in.
                onSectionClicked: {
                    (detailLoader.item as SectionStack)?.pop(null);
                    (detailLoader.item as DictionaryPage)?.focusSearch()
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
                        : window.sectionIndex === window.dictionarySection ? dictionaryDetail
                        : window.sectionIndex === window.videoSection ? videoDetail
                        : null
                }

                // Sized to the stage only while shown: a hidden page that
                // followed the sidebar's width would lay out and repaint its
                // cards on every frame of the slide.
                Loader {
                    id: settingsLoader

                    Binding on width {
                        when: settingsLoader.visible
                        value: sectionStage.width
                        restoreMode: Binding.RestoreNone
                    }
                    Binding on height {
                        when: settingsLoader.visible
                        value: sectionStage.height
                        restoreMode: Binding.RestoreNone
                    }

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

            // Shown, fading in, once the closing column is narrower than the
            // in-column toggle's trailing margin, so that toggle has left the
            // window and the two never show together; hidden at once on
            // expand, when the in-column toggle slides in at the same place.
            ToolbarButton {
                readonly property bool shown: !window.sidebarVisible
                                              && sidebarColumn.width < Theme.sourceListTitleTrailing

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
        // The glyphs keep their place as the capsule comes and goes.
        anchors.rightMargin: Theme.libraryToolbarInset - (framed ? Theme.spacingXs : 0)
        framed: backdrop !== null
        backdrop: window.pageBackdrop
        textHeavy: true
        y: (window.toolbarHeight - height) / 2
        hoverHeight: window.toolbarHeight
    }

    Loader {
        id: readerLoader

        active: false

        sourceComponent: Component {
            ReaderWindow {
                id: readerWindow

                transientParent: null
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
                transientParent: null
                ownerWindow: window
                onSubtitleSettingsRequested: section => {
                    window.showSettings(section)
                    window.raise()
                    window.requestActivate()
                }
            }
        }
    }

    Component {
        id: homeDetail

        SectionStack {
            id: homeStack

            restingWidth: window.pageRestingWidth
            toolbarInset: window.toolbarInset
            toolbarTrailingInset: window.toolbarTrailingInset
            initialItem: HomePage {
                id: homePage

                restingWidth: window.pageRestingWidth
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
                onSettingsRequested: window.showSettings("statisticsSection")
                // Leaving Home during the entrance destroys the page while
                // it still enters.
                onEnteringChanged: window.homeEntering = homePage.entering
                Component.onDestruction: window.homeEntering = false
            }
        }
    }

    Component {
        id: bookshelfDetail

        SectionStack {
            id: bookshelfStack

            restingWidth: window.pageRestingWidth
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
                onJitenSettingsRequested: window.showSettings("jitenSection")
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
            restingWidth: window.pageRestingWidth
            toolbarInset: window.toolbarInset
            toolbarTrailingInset: window.toolbarTrailingInset
            playerWindow: videoLoader.item
            onVideoOpened: function (url, subtitleUrl, fromBeginning) {
                window.requireVideoWindow()?.openVideo(url, subtitleUrl, fromBeginning)
            }
            onJitenSettingsRequested: window.showSettings("jitenSection")
            onSubtitleSettingsRequested: section => window.showSettings(section)
        }
    }

    Component {
        id: settingsDetail

        SettingsPage {
            toolbarInset: window.toolbarInset
        }
    }
}
