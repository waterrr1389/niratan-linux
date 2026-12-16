// SPDX-License-Identifier: GPL-3.0-or-later
//
// The application shell: a 240-wide section sidebar beside the selected
// detail, following NativeMac/NativeMacRootView.swift `rootContent` and
// `selectedSection`, NativeMac/NativeMacDetailView.swift `body`, and the
// WindowGroup frame in NativeMac/HoshiNativeMacApp.swift (900x620 minimum).
// The window opens at 960x640 and its title is the selected section's title.
//
// Decision: every window keeps the native Linux title bar. Below it the
// sidebar runs the full height with the sidebar toggle in its top row, where
// the macOS window toolbar puts it; the toggle collapses the sidebar to width
// 0 and restores it to 240. While it is collapsed the toggle floats at the
// detail's leading edge, and a page that draws its own toolbar row is told to
// leave room for it (`toolbarInset`). Pages that do not draw a toolbar row yet
// sit below a plain 52 px band.
//
// Sections follow NativeMacSection: Bookshelf, Dictionary, Video and Settings;
// manga is out of scope. Bookshelf shows LibraryPage and keeps its toolbar
// statistics page as an overlay with a back that returns to the shelf.
// Dictionary hides its back control. Settings draws its own toolbar and
// source list, following NativeMac/NativeReuseViews.swift NativeSettingsReuseView.
// Video shows VideoLibraryPage only; opening a video shows or raises the
// single dedicated VideoWindow, which holds PlayerPage. The main window draws
// no player controls and stays independent of that window.
//
// The reader is not a section: opening a book opens or raises the single
// ReaderWindow after ReaderViewModel.openBook succeeds, following
// ReaderWindowPresenter.makeWindow.
//
// Linux start-up order (no Mac counterpart): ReaderWindow and VideoWindow hold
// web views, and the first web view or web profile access starts Chromium,
// which costs more than the bookshelf. Neither window exists at start. A
// moment after this window's first frame (warmUpDelay), once the covers that
// finish decoding after it are drawn, the shell warms up in three steps, each
// on its own pass of the event loop so input and frames run between them: the
// web profile, the reader window, the video window. Each window is created
// whole: Qt cannot destroy a web view whose creation was spread over frames
// and not finished, which an incubating window meets when the application
// quits. A use that comes earlier (opening a book or a video, the Dictionary
// section) sets up the profile and creates the window it needs at once, so the
// request is handled in full. Settings changes reach only a created video
// window; a window created later reads the current settings.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Niratan

ApplicationWindow {
    id: window

    visible: true
    width: Theme.windowDefaultWidth
    height: Theme.windowDefaultHeight
    minimumWidth: Theme.windowMinimumWidth
    minimumHeight: Theme.windowMinimumHeight
    title: window.sectionTitles[window.sectionIndex]
    color: Theme.windowBackground

    property int sectionIndex: 0
    property bool sidebarVisible: true
    property int bookshelfDepth: 1
    // Counts reader window closes, so the bookshelf reloads its progress the
    // way Swift's readerWindowProgressDidChange makes it call loadBooks().
    property int readerCloses: 0

    readonly property int toolbarHeight: Theme.sourceListToolbarHeight
    readonly property bool pageOwnsToolbar: window.sectionIndex === 3
                                            || window.sectionIndex === 2
                                            || window.sectionIndex === 1
                                            || window.sectionIndex === 0

    readonly property var sectionTitles: [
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

    function showSettingsIfSelected() {
        const settings = settingsLoader.item as SettingsPage
        if (window.sectionIndex !== 3) {
            settings?.leave()
            return
        }
        window.settingsVisited = true
        settings?.enter()
    }

    onSectionIndexChanged: window.showSettingsIfSelected()
    Component.onCompleted: window.showSettingsIfSelected()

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


    RowLayout {
        anchors.fill: parent
        spacing: 0

        Sidebar {
            id: sidebar

            Layout.preferredWidth: window.sidebarVisible ? Theme.shellSidebarWidth : 0
            Layout.fillHeight: true
            visible: window.sidebarVisible
            selected: window.sectionIndex
            Component.onCompleted: sidebar.forceActiveFocus()
            onSectionSelected: function (index) {
                window.sectionIndex = index
            }
            onToggleRequested: window.sidebarVisible = false
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            Loader {
                id: detailLoader

                anchors.fill: parent
                anchors.topMargin: window.pageOwnsToolbar ? 0 : window.toolbarHeight
                sourceComponent: window.sectionIndex === 0 ? bookshelfDetail
                    : window.sectionIndex === 1 ? window.webDetail(dictionaryDetail)
                    : window.sectionIndex === 2 ? videoDetail
                    : null
            }

            Loader {
                id: settingsLoader

                anchors.fill: parent
                active: window.settingsVisited
                visible: window.sectionIndex === 3
                enabled: visible
                sourceComponent: settingsDetail
            }

            Connections {
                target: settingsLoader.item

                function onVideoSettingsChanged() {
                    (videoLoader.item as VideoWindow)?.reloadVideoSettings()
                }
            }

            ToolbarButton {
                x: Theme.sourceListTitleTrailing
                y: (window.toolbarHeight - height) / 2
                visible: !window.sidebarVisible
                symbol: "sidebar.leading"
                help: qsTr("Toggle Sidebar")
                onClicked: window.sidebarVisible = true
            }
        }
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
        id: bookshelfDetail

        StackView {
            id: bookshelfStack

            // Both sliding pages stay inside the detail pane during navigation.
            clip: true

            // The Basic style's 400 ms default is twice the slowest motion
            // token; push and pop take the panel pair instead, keeping the
            // default's directions.
            readonly property int slide: (bookshelfStack.mirrored ? -1 : 1) * bookshelfStack.width

            pushEnter: Transition {
                XAnimator {
                    from: bookshelfStack.slide
                    to: 0
                    duration: Theme.motionSlow
                    easing.type: Theme.easingEmphasis
                }
            }
            pushExit: Transition {
                XAnimator {
                    from: 0
                    to: -bookshelfStack.slide
                    duration: Theme.motionSlow
                    easing.type: Theme.easingEmphasis
                }
            }
            popEnter: Transition {
                XAnimator {
                    from: -bookshelfStack.slide
                    to: 0
                    duration: Theme.motionSlow
                    easing.type: Theme.easingEmphasis
                }
            }
            popExit: Transition {
                XAnimator {
                    from: 0
                    to: bookshelfStack.slide
                    duration: Theme.motionSlow
                    easing.type: Theme.easingEmphasis
                }
            }

            onDepthChanged: window.bookshelfDepth = bookshelfStack.depth
            Component.onDestruction: window.bookshelfDepth = 1

            initialItem: LibraryPage {
                toolbarInset: window.sidebarVisible ? 0 : 44
                readerCloses: window.readerCloses
                onBookOpened: function (folder) {
                    window.openReader(folder)
                }
                onStatisticsRequested: if (!bookshelfStack.busy) bookshelfStack.push(statisticsDetail)
            }

            Component {
                id: statisticsDetail

                StatisticsPage {
                    toolbarInset: window.sidebarVisible ? 0 : 44
                    onBackRequested: bookshelfStack.pop()
                }
            }
        }
    }

    Component {
        id: dictionaryDetail

        DictionaryPage {
            toolbarInset: window.sidebarVisible ? 0 : 44
        }
    }

    Component {
        id: videoDetail

        VideoLibraryPage {
            toolbarInset: window.sidebarVisible ? 0 : 44
            playerWindow: videoLoader.item
            onVideoOpened: function (url, subtitleUrl, fromBeginning) {
                window.requireVideoWindow()?.openVideo(url, subtitleUrl, fromBeginning)
            }
        }
    }

    Component {
        id: settingsDetail

        SettingsPage {
            toolbarInset: window.sidebarVisible ? 0 : 44
        }
    }
}
