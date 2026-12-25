// SPDX-License-Identifier: GPL-3.0-or-later
//
// Local sources only. While the Video window has a session open, thumbnail
// generation is suspended and already-published frames stay drawn. Opening
// selects the row first, then emits `videoOpened`; a row whose file
// disappeared shows the view model's error and emits nothing.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import Niratan
import "../icons/icon_map.js" as IconMap
import "../video/video_library_modes.js" as VideoModes
import "../video/video_open.js" as VideoOpen

Item {
    id: page

    signal videoOpened(url videoUrl, url subtitleUrl, bool fromBeginning)
    // Settings on the form that holds the Jiten account.
    signal jitenSettingsRequested()
    // And on the one that holds a subtitle site's account.
    signal subtitleSettingsRequested(string section)

    // The width the page comes to rest at while the window's sidebar moves; it
    // decides whether the mode column shows.
    property real restingWidth: page.width
    property real toolbarInset: 0
    // Room the window asks for at the toolbar row's trailing end, where its
    // window buttons sit.
    property real toolbarTrailingInset: 0
    // Whether the posters scroll beneath the toolbar row, whose groups are then
    // glass; the header then scrolls with them.
    readonly property bool postersBeneath: InterfaceGlass.style > 0 && content.view.visible
                                           && page.GraphicsInfo.api !== GraphicsInfo.Software
    readonly property alias toolbarBackdrop: toolbar.backdrop
    readonly property int toolbarHeight: Theme.sourceListToolbarHeight

    // Set by the shell; the page refreshes its history when the Video window
    // closes, keeping the section's mode, sort and selection.
    property var playerWindow

    // Narrow windows spend their width on the app sidebar, so the modes move
    // into the title menu.
    readonly property bool showsLibrarySidebar: page.restingWidth >= 760
    // How far the mode column is open, 0 to 1, on the window sidebar's preset:
    // the column is uncovered as that sidebar leaves and covered as it returns.
    property real columnOpen
    Spring on columnOpen {
        to: page.showsLibrarySidebar ? 1 : 0
        preset: Spring.Snappy
    }

    readonly property string modeTitle: VideoModes.entry(video.displayMode)?.title ?? ""
    readonly property var sections: video.sections

    // A missing file leaves the view model's error behind and emits nothing
    // (video_open.js).
    function openItem(row, fromBeginning) {
        const opened = VideoOpen.openItem(video, row, fromBeginning)
        if (opened)
            page.videoOpened(opened.url, opened.subtitleUrl, opened.fromBeginning)
    }

    function revealItem(row) {
        if (row && row.path)
            Qt.openUrlExternally(video.folderUrl(row.path))
    }

    // Re-reads the playback history after the player closes.
    function refreshPlayback() {
        video.refreshPlaybackHistory()
    }

    VideoLibraryViewModel {
        id: video

        objectName: "videoLibraryModel"
    }

    Component.onCompleted: video.load()

    // Thumbnail generation pauses for the player session's whole lifetime,
    // including lookup and mining.
    VideoPlayerWatch {
        model: video
        playerWindow: page.playerWindow
        onVideoClosed: page.refreshPlayback()
    }

    VideoLibraryDialogs {
        id: dialogs

        width: page.width
        height: page.height
        z: 20
        model: video
    }

    JitenWordsPanel {
        id: wordsPanel

        onSettingsRequested: page.jitenSettingsRequested()
    }

    SeasonSubtitlesPanel {
        id: seasonPanel

        onSettingsRequested: section => page.subtitleSettingsRequested(section)
    }

    // As the window's sidebar column: the mode column keeps its full width and
    // slides with the trailing edge, and takes no input while it closes.
    Item {
        id: sidebarColumn

        width: Math.max(0, Math.round(sidebar.width * page.columnOpen))
        height: parent.height
        visible: width > 0
        clip: width < sidebar.width

        VideoLibrarySidebar {
            id: sidebar

            objectName: "librarySidebar"
            x: sidebarColumn.width - width
            width: Math.round(Math.min(230, Math.max(176, page.width * 0.24)))
            height: parent.height
            enabled: page.showsLibrarySidebar
            model: video
            toolbarInset: page.toolbarInset
        }
    }

    Rectangle {
        id: columnSeparator

        x: sidebarColumn.width
        width: sidebarColumn.visible ? Theme.hairlineWidth : 0
        height: parent.height
        color: Theme.separator
    }

    Item {
        id: detail

        x: columnSeparator.x + columnSeparator.width
        width: page.width - x
        height: page.height

        VideoLibraryToolbar {
            id: toolbar

            // Above the content header and the grid; the scanning overlay
            // stays above it.
            z: 2
            view: page.postersBeneath ? content.view : null
            width: parent.width
            height: page.toolbarHeight
            model: video
            // The mode column takes the floating toggle's room as it opens.
            toolbarInset: Math.max(0, page.toolbarInset - detail.x)
            toolbarTrailingInset: page.toolbarTrailingInset
            onAddFolderRequested: dialogs.openFolderPicker()
        }

        // The mode title and the visible row count; narrow windows turn the
        // title into the mode menu.
        Item {
            id: contentHeader

            anchors.top: toolbar.bottom
            anchors.topMargin: page.postersBeneath ? -Math.min(content.scrolled, toolbar.height + height) : 0
            z: 1
            anchors.left: parent.left
            anchors.right: parent.right
            height: Theme.videoContentHeaderHeight
            visible: video.hasSources

            Row {
                x: Theme.spacingLg
                anchors.verticalCenter: parent.verticalCenter
                spacing: Theme.spacingSm

                StyledLabel {
                    id: headerTitle

                    anchors.baseline: headerCount.baseline
                    text: page.modeTitle
                    textStyle: Theme.title2Font
                    weight: Theme.weightSemibold
                    elide: Text.ElideRight
                }

                StyledLabel {
                    id: headerCount

                    objectName: "headerCount"
                    text: video.itemCount
                    textStyle: Theme.title3Font
                    secondary: true
                    monospacedDigits: true
                }

                Icon {
                    visible: !page.showsLibrarySidebar
                    anchors.verticalCenter: parent.verticalCenter
                    name: "chevron.down"
                    size: Theme.videoSectionChevron
                    color: Theme.textSecondary
                }
            }

            // The title becomes the mode menu while the mode column is hidden.
            Item {
                id: modeMenuButton

                objectName: "modeMenu"
                visible: !page.showsLibrarySidebar
                anchors.fill: parent

                signal clicked()

                onClicked: modeMenuPopup.popup()

                TapHandler {
                    gesturePolicy: TapHandler.ReleaseWithinBounds
                    onTapped: modeMenuButton.clicked()
                }
            }

            GlassMenu {
                id: modeMenuPopup

                Repeater {
                    model: VideoModes.offered(VideoModes.libraryModes, video.modeCounts,
                                              video.displayMode).concat([VideoModes.missingMode])

                    delegate: MenuItem {
                        required property var modelData

                        text: modelData.title
                        icon.source: IconMap.source(modelData.symbol)
                        onTriggered: video.displayMode = modelData.mode
                    }
                }

                MenuSeparator {}

                Repeater {
                    model: VideoModes.offered(VideoModes.organizationModes, video.modeCounts,
                                              video.displayMode)

                    delegate: MenuItem {
                        required property var modelData

                        text: modelData.title
                        icon.source: IconMap.source(modelData.symbol)
                        onTriggered: video.displayMode = modelData.mode
                    }
                }
            }
        }

        VideoLibraryContent {
            id: content

            anchors.top: page.postersBeneath ? parent.top
                         : contentHeader.visible ? contentHeader.bottom : toolbar.bottom
            topInset: page.postersBeneath ? toolbar.height + contentHeader.height : 0
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            model: video
            sections: page.sections
            onOpenRequested: function (row, fromBeginning) {
                page.openItem(row, fromBeginning)
            }
            onMarkWatchedRequested: function (row) {
                if (row)
                    video.markWatched(row.id)
            }
            onClearProgressRequested: function (row) {
                if (row)
                    video.clearProgress(row.id)
            }
            onRevealRequested: function (row) {
                page.revealItem(row)
            }
            onWordsRequested: function (row) {
                if (row)
                    wordsPanel.showVideo(row.path, row.displayTitle, video.miningTitle(row.path))
            }
            onSeasonSubtitlesRequested: function (row) {
                if (row)
                    seasonPanel.showVideos(video.seasonPaths(row.id), row.organization.seriesName)
            }
            onSectionSubtitlesRequested: section => seasonPanel.showVideos(
                                             section.rows.map(row => row.path), section.title)
            onDeleteCollectionRequested: function (collectionId) {
                dialogs.askDeleteCollection(collectionId)
            }
            onRemoveFolderRequested: folder => dialogs.askRemoveFolder(folder)
            onAddFolderRequested: dialogs.openFolderPicker()
        }

        Item {
            id: scanningOverlay

            objectName: "scanningOverlay"
            anchors.fill: parent
            z: 3
            visible: video.isScanning

            // The scrim covers the library and its toolbar while a scan runs.
            InputShield {}

            Rectangle {
                anchors.fill: parent
                color: Theme.windowBackground
                opacity: 0.85
            }

            Column {
                anchors.centerIn: parent
                spacing: Theme.spacingMd

                BusyIndicator {
                    anchors.horizontalCenter: parent.horizontalCenter
                    running: scanningOverlay.visible
                }

                StyledLabel {
                    text: qsTr("Scanning Video Folders…")
                    textStyle: Theme.bodyFont
                }
            }
        }
    }
}
