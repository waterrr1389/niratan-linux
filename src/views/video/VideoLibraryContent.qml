// SPDX-License-Identifier: GPL-3.0-or-later
//
// Series, Folders and Collections sections collapse from their header; a single
// generated section hides its header. Each created row and card receives the
// view model so it can ask for its item's thumbnail and read the published URL.
//
// Expanding lists a section's rows at once and grows each from no height;
// collapsing shrinks them to no height first and collapses the section once they
// are closed.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import Niratan
import "../icons/icon_map.js" as IconMap
import "video_library_modes.js" as VideoModes

Item {
    id: content

    property var model
    property var sections: []
    property var collapsedSections: ({})
    // The section whose rows are closing before it collapses, and the one
    // whose rows were just listed and grow in.
    property string closingSection: ""
    property int closingIndex: -1
    property string openingSection: ""

    // The room the page's header and toolbar take over the top of the list.
    property real topInset: 0
    readonly property alias view: libraryList
    // How far the list is scrolled from its top.
    readonly property real scrolled: libraryList.contentY - libraryList.originY + libraryList.topMargin

    signal openRequested(var row, bool fromBeginning)
    signal markWatchedRequested(var row)
    signal clearProgressRequested(var row)
    signal revealRequested(var row)
    signal wordsRequested(var row)
    signal seasonSubtitlesRequested(var row)
    signal sectionSubtitlesRequested(var section)
    signal deleteCollectionRequested(string collectionId)
    signal removeFolderRequested(var folder)
    signal addFolderRequested()

    readonly property bool hasSections: sections.length > 0
    readonly property bool listMode: model && model.layoutMode === "list"
    readonly property string mode: model ? model.displayMode : ""
    readonly property bool collapsible: model ? model.collapsibleSections : false
    property var contextRow: null

    function sectionCollapsed(sectionId) {
        return content.collapsedSections[sectionId] === true
    }

    function toggleSection(sectionId, index) {
        content.finishClosing()
        if (content.collapsedSections[sectionId] === true) {
            content.openingSection = sectionId
            openingWindow.restart()
            content.setCollapsed(sectionId, false, index)
        } else {
            content.closingSection = sectionId
            content.closingIndex = index
            closingWindow.restart()
        }
    }

    function setCollapsed(sectionId, collapsed, index) {
        var next = Object.assign({}, content.collapsedSections)
        if (collapsed)
            next[sectionId] = true
        else
            delete next[sectionId]
        content.collapsedSections = next
        // The section keeps its index when only its own rows change.
        libraryList.positionViewAtIndex(index, ListView.Contain)
    }

    // Collapses the section whose rows are closing, at once.
    function finishClosing() {
        closingWindow.stop()
        if (content.closingSection.length === 0)
            return
        const sectionId = content.closingSection
        content.closingSection = ""
        content.setCollapsed(sectionId, true, content.closingIndex)
    }

    function finishOpening() {
        content.openingSection = ""
    }

    // The rows' spring has closed them by the time this ends; it scales with
    // the animation speed, as the spring does.
    Timer {
        id: closingWindow

        interval: Theme.motionSlow
        onTriggered: content.finishClosing()
    }

    // Rows the view lays out within this window after an expansion grow in;
    // later ones, created by scrolling, appear at rest.
    Timer {
        id: openingWindow

        interval: Theme.motionSlow
        onTriggered: content.finishOpening()
    }

    // A single viewport owns the scroll extent. Each poster delegate covers
    // one visual grid row, so even a section with hundreds of cards stays lazy.
    function entries(columns) {
        const result = []
        const collapsible = content.collapsible
        for (const section of sections) {
            const firstGap = result.length === 0 ? 0 : listMode ? 2 : 30
            const showHeader = section.showsHeader
            const expanded = !collapsible || !sectionCollapsed(section.id)
            if (showHeader)
                result.push({ section: section, gap: firstGap, expanded: expanded })
            if (!expanded)
                continue
            const rows = section.rows
            for (let i = 0; i < rows.length; i += columns) {
                const gap = i === 0 ? (showHeader ? (listMode ? 2 : 12) : firstGap)
                                    : (listMode ? 2 : 26)
                if (listMode)
                    result.push({ row: rows[i], gap: gap, separator: i + 1 < rows.length,
                                  sectionId: section.id })
                else
                    result.push({ cards: rows.slice(i, i + columns), gap: gap,
                                  sectionId: section.id })
            }
        }
        return result
    }

    function openContextMenu(row, position) {
        contextRow = row
        contextMenuLoader.active = true
        const menu = contextMenuLoader.item as Menu
        menu.popup(content, position.x, position.y)
    }

    // Another mode staggers the visible posters in; a new search result only
    // the posters it adds. Sorting, rescans, thumbnails, collapsing a section
    // and the list layout show them at rest.
    Connections {
        target: content.model

        function onDisplayModeChanged() {
            posterEntrance.enterAll()
        }

        function onSearchTextChanged() {
            posterEntrance.enterNew()
        }
    }

    GridEntranceCue {
        id: posterEntrance

        view: libraryList
        glides: false
        keys: {
            const ids = []
            for (const section of content.sections) {
                for (const row of section.rows)
                    ids.push(row.id)
            }
            return ids
        }
    }

    function modeSymbol(mode) {
        return VideoModes.entry(mode)?.symbol ?? "folder"
    }

    UnavailableView {
        id: noSources

        anchors.centerIn: parent
        width: Math.min(Theme.unavailableWidth, content.width - 2 * Theme.spacingXl)
        visible: content.model !== null && !content.model.hasSources
        symbol: "film.stack"
        title: qsTr("No Video Folders")
        message: qsTr("Add a local folder to build your video bookshelf.")

        FormButton {
            id: addFolderButton

            objectName: "emptyAddFolderButton"
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Add Video Folder")
            glyph: "folder.badge.plus"
            prominent: true
            sizeToLabel: true
            onClicked: content.addFolderRequested()
        }
    }

    // Sources but nothing in this mode.
    UnavailableView {
        anchors.centerIn: parent
        width: Math.min(Theme.unavailableWidth, content.width - 2 * Theme.spacingXl)
        visible: content.model !== null && content.model.hasSources
                 && !content.hasSections
        symbol: content.modeSymbol(content.model ? content.model.displayMode : "")
        title: content.model ? content.model.emptyTitle : ""
        message: content.model ? content.model.emptyDescription : ""
    }

    ListView {
        id: libraryList

        readonly property int sideMargin: content.listMode ? Theme.videoListSideInset
                                                            : Theme.spacingLg
        readonly property real rowWidth: Math.max(0, width - 2 * sideMargin)
        readonly property real posterWidth: content.model ? content.model.posterWidth
                                                       : Theme.videoPosterDefaultWidth
        readonly property int columnCount: content.listMode ? 1
                                          : Math.max(1, Math.floor((rowWidth + Theme.videoPosterSpacing)
                                                     / (posterWidth + Theme.videoPosterSpacing)))
        readonly property real cellWidth: Math.min(posterWidth * Theme.videoPosterGrowth,
            Math.max(posterWidth,
                     (rowWidth - (columnCount - 1) * Theme.videoPosterSpacing) / columnCount))

        objectName: content.listMode ? "videoLibraryList" : "videoLibraryPosterList"
        anchors.fill: parent
        visible: content.hasSections
        clip: true
        acceptedButtons: Qt.NoButton
        boundsBehavior: Flickable.StopAtBounds
        topMargin: content.topInset + Theme.spacingXs
        bottomMargin: Theme.spacingXl
        currentIndex: -1
        keyNavigationEnabled: false
        cacheBuffer: 0
        model: content.entries(columnCount)
        ScrollBar.vertical: ScrollBar {
            topPadding: Theme.scrollBarPadding + content.topInset
        }

        delegate: Item {
            id: entry

            required property var modelData
            required property int index

            // A section's row: 1 at rest, toward 0 while its section closes,
            // and from 0 when its section has just opened.
            readonly property string sectionId: entry.modelData.sectionId ?? ""
            property real reveal

            Spring on reveal {
                id: revealSpring

                to: entry.sectionId.length > 0 && entry.sectionId === content.closingSection ? 0 : 1
                preset: Spring.Snappy
            }

            Component.onCompleted: {
                if (entry.sectionId.length > 0 && entry.sectionId === content.openingSection)
                    revealSpring.reset(0)
            }

            width: libraryList.width
            height: (body.height + modelData.gap) * entry.reveal
            clip: entry.reveal < 1
            opacity: entry.reveal

            Loader {
                id: body

                x: libraryList.sideMargin
                y: entry.modelData.gap
                width: libraryList.rowWidth
                sourceComponent: entry.modelData.section ? sectionHeader
                                 : entry.modelData.row ? listRow : posterRow
            }

            Component {
                id: sectionHeader

                VideoLibrarySectionHeader {
                    objectName: "sectionHeader"
                    title: entry.modelData.section.title
                    count: entry.modelData.section.rows.length
                    collapsible: content.collapsible
                    expanded: entry.modelData.expanded
                              && entry.modelData.section.id !== content.closingSection
                    hasCollection: entry.modelData.section.collectionId.length > 0
                    folders: entry.modelData.section.sources ?? []
                    onRemoveFolderRequested: folder => content.removeFolderRequested(folder)
                    onClicked: content.toggleSection(entry.modelData.section.id, entry.index)
                    onSubtitlesRequested: content.sectionSubtitlesRequested(entry.modelData.section)
                    onDeleteCollectionRequested: content.deleteCollectionRequested(
                                                     entry.modelData.section.collectionId)
                    Component.onCompleted: {
                        if (entry.modelData.section.id === content.openingSection)
                            turnFromCollapsed()
                    }
                }
            }

            Component {
                id: listRow

                Column {
                    VideoLibraryListRow {
                        id: videoRow

                        objectName: "videoRow"
                        width: parent.width
                        rowData: entry.modelData.row
                        thumbnailUrl: content.model
                                      ? (content.model.thumbnailUrls[rowData.id] ?? "") : ""
                        selected: content.model.selectedItemID === rowData.id
                        onThumbnailRequested: content.model.requestThumbnail(rowData.id)
                        onClicked: content.openRequested(rowData, false)
                        onContextMenuRequested: (position) => content.openContextMenu(
                            rowData, videoRow.mapToItem(content, position.x, position.y))
                    }

                    // No separator after a section's last row.
                    Rectangle {
                        x: Theme.videoRowLeading
                        width: parent.width - 2 * Theme.videoRowLeading
                        height: Theme.hairlineWidth
                        color: Theme.separator
                        visible: entry.modelData.separator
                    }
                }
            }

            Component {
                id: posterRow

                Row {
                    spacing: Theme.videoPosterSpacing

                    Repeater {
                        model: entry.modelData.cards

                        delegate: VideoLibraryPosterCard {
                            id: videoCard

                            required property var modelData

                            objectName: "videoCard"
                            posterWidth: libraryList.cellWidth
                            rowData: modelData
                            thumbnailUrl: content.model
                                          ? (content.model.thumbnailUrls[rowData.id] ?? "") : ""
                            selected: content.model.selectedItemID === rowData.id
                            onThumbnailRequested: content.model.requestThumbnail(rowData.id)
                            onClicked: content.openRequested(rowData, false)
                            onContextMenuRequested: (position) => content.openContextMenu(
                                rowData, videoCard.mapToItem(content, position.x, position.y))
                        }
                    }
                }
            }
        }
    }

    Loader {
        id: contextMenuLoader

        active: false
        sourceComponent: GlassMenu {
            id: contextMenu

            objectName: "videoContextMenu"
            width: Theme.libraryMenuWidth

            MenuItem {
                text: qsTr("Play from Beginning")
                icon.source: IconMap.source("backward.end")
                onTriggered: {
                    contextMenu.close()
                    content.openRequested(content.contextRow, true)
                }
            }
            MenuItem {
                text: qsTr("Mark as Watched")
                icon.source: IconMap.source("checkmark.circle")
                onTriggered: {
                    contextMenu.close()
                    content.markWatchedRequested(content.contextRow)
                }
            }
            MenuItem {
                text: qsTr("Clear Progress")
                icon.source: IconMap.source("xmark.circle")
                enabled: !!content.contextRow && !!content.contextRow.playback
                onTriggered: {
                    contextMenu.close()
                    content.clearProgressRequested(content.contextRow)
                }
            }
            MenuSeparator {}
            MenuItem {
                objectName: "wordsToLearnItem"
                text: qsTr("Words to Learn First…")
                icon.source: IconMap.source("character.book.closed.ja")
                onTriggered: {
                    contextMenu.close()
                    content.wordsRequested(content.contextRow)
                }
            }
            MenuItem {
                objectName: "seasonSubtitlesItem"
                text: qsTr("Find Subtitles for This Season…")
                icon.source: IconMap.source("captions.bubble")
                onTriggered: {
                    contextMenu.close()
                    content.seasonSubtitlesRequested(content.contextRow)
                }
            }
            MenuItem {
                text: qsTr("Reveal in File Manager")
                icon.source: IconMap.source("folder")
                onTriggered: {
                    contextMenu.close()
                    content.revealRequested(content.contextRow)
                }
            }
        }
    }
}
