// SPDX-License-Identifier: GPL-3.0-or-later
//
// The bookshelf section, following NativeMac/NativeReuseViews.swift
// `NativeBookshelfReuseView` (`bookshelfContent`, `shelfDetail`,
// `toolbarContent`, `shelfTitle`), Features/Bookshelf/LibraryShelfSidebar.swift
// (`LibraryShelfLayout`, `LibraryShelfDetailHeader`, `LibraryShelfEmptyView`,
// `LibraryCoverSizeButton`), Features/Bookshelf/ShelfView.swift (the adaptive
// grid) and Features/Bookshelf/BookCell.swift (the context menu, rename sheet
// and confirmations).
//
// The shelf column takes 24% of the width, clamped to 176..230, and the
// detail the rest. The detail's top row is the window toolbar: the search
// field (prompt "Search Books") at its leading edge, then the primary group
// with Sort (a menu of Recent, Title and Manual), Select Books, Cover Size (a
// popover slider from 110 to 240 in steps of 10), Statistics (while statistics
// are enabled) and Import EPUB. While selecting, Done leads the row and the
// group holds Move to Shelf and Delete; the search field hides but keeps its
// query and filter, so Done returns to them. Below, the selection's title in
// title2 semibold with its count, then the grid: columns exactly `coverWidth`
// wide, 20 apart, with 20 between rows and 16 of side padding, aligned to the
// leading edge. An empty library shows "No Books"; an empty selection shows
// the empty-shelf copy for its kind.
//
// Search follows NativeReuseViews.displayedSection: the query is trimmed and
// matched case-insensitively against the display title and the stored title,
// after the shelf's sort, so matches keep the sorted order. A filtered shelf
// allows no cover reordering, and no matches replace the shelf's empty message
// with "No Results" naming the query.
//
// BookshelfFileDropTarget wraps the shelf: a drag with at least one EPUB is
// accepted as a copy and its files are imported, while other drags are
// refused. importBooksProgress follows BookshelfViewModel.importBooks: a
// blocking overlay shows "Importing k / n..." during a multi-file batch.
//
// Out of scope: Google Drive rows and refresh, Z-Library and sync actions.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import Niratan
import "../icons/icon_map.js" as IconMap

Item {
    id: page

    signal bookOpened(string folder)
    signal statisticsRequested()

    // Room the window asks for at the toolbar row's leading edge, where its
    // sidebar toggle floats while the sidebar is collapsed.
    property real toolbarInset: 0
    // Room the window asks for at the toolbar row's trailing end, where its
    // window buttons sit.
    property real toolbarTrailingInset: 0
    readonly property int toolbarHeight: Theme.sourceListToolbarHeight
    // Raised by the window each time the reader closes; the shelf then
    // reloads the progress the reader saved.
    property int readerCloses: 0

    onReaderClosesChanged: library.refresh()

    property bool selecting: false
    property var selectedFolders: ({})
    readonly property int selectedCount: Object.keys(page.selectedFolders).length

    // The view model's search result (NativeReuseViews.displayedSection), read
    // once for the grid, its header count, the empty state and drag hits.
    readonly property var displayedBooks: library.displayedBooks

    function clearSelection() {
        page.selecting = false
        page.selectedFolders = ({})
    }

    function toggleSelection(folder) {
        const next = Object.assign({}, page.selectedFolders)
        if (next[folder])
            delete next[folder]
        else
            next[folder] = true
        page.selectedFolders = next
    }

    LibraryViewModel {
        id: library

        onBookOpened: folder => page.bookOpened(folder)
    }

    // The global Enable Statistics setting, read when the page is created;
    // the window recreates the page each time the section is shown.
    SettingsViewModel {
        id: settings
    }

    Connections {
        target: library

        // Another shelf or smart list enters its visible cards; a new search
        // result only the cards it adds. A reorder (a drag, a sort, Recent
        // moving the book just read) glides the books to their new cells
        // (gridEntrance sees it in the keys); every other change shows them
        // at rest.
        function onSelectionChanged() {
            gridEntrance.enterAll()
        }

        function onSearchQueryChanged() {
            gridEntrance.enterNew()
        }
    }

    BookAccessRecorder {
        model: library
    }

    FileDialog {
        id: importDialog

        title: qsTr("Import EPUB")
        nameFilters: [qsTr("EPUB books (*.epub)")]
        fileMode: FileDialog.OpenFiles
        onAccepted: library.importBooks(selectedFiles)
    }

    LibraryDialogs {
        id: dialogs

        objectName: "libraryDialogs"
        model: library
        onBulkDeleted: page.clearSelection()
    }

    LibraryErrorAlert {
        model: library
    }

    LibraryShelfSidebar {
        id: shelfColumn

        width: Math.min(Theme.shelfColumnMaximumWidth,
                       Math.max(Theme.shelfColumnMinimumWidth, page.width * Theme.shelfColumnShare))
        height: parent.height
        model: library
        title: qsTr("Bookshelf")
        toolbarInset: page.toolbarInset
    }

    Rectangle {
        x: shelfColumn.width
        width: Theme.hairlineWidth
        height: parent.height
        color: Theme.separator
    }

    Item {
        id: detail

        x: shelfColumn.width + Theme.hairlineWidth
        width: page.width - x
        height: page.height

        // The toolbar row.
        Item {
            id: toolbar

            width: parent.width
            height: page.toolbarHeight

            // The selection toolbar's Done is a toolbar item like the groups
            // on the trailing side.
            ToolbarGroup {
                x: Theme.spacingLg
                anchors.verticalCenter: parent.verticalCenter
                visible: page.selecting

                ToolbarButton {
                    objectName: "selectionDoneButton"
                    text: qsTr("Done")
                    // NativeBookshelfReuseView.toolbarContent sets Done semibold.
                    font.weight: Theme.weightSemibold
                    onClicked: page.clearSelection()
                }
            }

            // .searchable(placement: .toolbar): the query stays while selecting
            // even though the field is not part of the selection toolbar.
            SearchBar {
                id: searchBar

                objectName: "librarySearchBar"
                fieldObjectName: "librarySearchField"
                inToolbar: true
                x: Theme.spacingLg
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(Theme.librarySearchMaximumWidth,
                                Math.max(Theme.librarySearchMinimumWidth,
                                         toolbar.width * Theme.librarySearchShare))
                visible: !page.selecting
                placeholderText: qsTr("Search Books")
                text: library.searchQuery
                onTextChanged: {
                    if (library.searchQuery !== text)
                        library.searchQuery = text
                }
            }

            ToolbarGroup {
                anchors.right: parent.right
                anchors.rightMargin: Theme.libraryToolbarInset + page.toolbarTrailingInset
                anchors.verticalCenter: parent.verticalCenter
                visible: !page.selecting

                ToolbarButton {
                    id: sortButton

                    symbol: "arrow.up.arrow.down"
                    help: qsTr("Sort Books")
                    onClicked: sortMenu.popup(sortButton, 0, sortButton.height + Theme.spacingXs)
                }
                ToolbarButton {
                    objectName: "selectBooksButton"
                    symbol: "checklist"
                    help: qsTr("Select Books")
                    onClicked: page.selecting = true
                }
                ToolbarButton {
                    id: coverSizeButton

                    symbol: "square.resize"
                    help: qsTr("Cover Size")
                    onClicked: coverSizePopup.open()
                }
                ToolbarButton {
                    visible: settings.enableStatistics
                    symbol: "chart.xyaxis.line"
                    help: qsTr("Statistics")
                    onClicked: page.statisticsRequested()
                }
                ToolbarButton {
                    symbol: "plus"
                    help: qsTr("Import EPUB")
                    onClicked: importDialog.open()
                }
            }

            ToolbarGroup {
                anchors.right: parent.right
                anchors.rightMargin: Theme.libraryToolbarInset + page.toolbarTrailingInset
                anchors.verticalCenter: parent.verticalCenter
                visible: page.selecting

                ToolbarButton {
                    id: moveButton

                    symbol: "folder"
                    help: qsTr("Move to Shelf")
                    enabled: page.selectedCount > 0
                    onClicked: moveMenu.popup(moveButton, 0, moveButton.height + Theme.spacingXs)
                }
                ToolbarButton {
                    symbol: "trash"
                    help: qsTr("Delete")
                    enabled: page.selectedCount > 0
                    onClicked: dialogs.confirmBulkDelete(Object.keys(page.selectedFolders))
                }
            }
        }

        Menu {
            id: sortMenu

            Repeater {
                model: [
                    { title: qsTr("Recent"), symbol: "clock" },
                    { title: qsTr("Title"), symbol: "textformat.size.larger.ja" },
                    { title: qsTr("Manual"), symbol: "line.3.horizontal" }
                ]

                delegate: MenuItem {
                    required property int index
                    required property var modelData

                    text: modelData.title
                    icon.source: IconMap.source(modelData.symbol)
                    checkable: true
                    checked: library.sortOption === index
                    onTriggered: library.sortOption = index
                }
            }
        }

        Menu {
            id: moveMenu

            MenuItem {
                text: qsTr("None")
                icon.source: IconMap.source("tray")
                onTriggered: {
                    library.moveBooksToShelf(Object.keys(page.selectedFolders), "")
                    page.clearSelection()
                }
            }

            Repeater {
                model: library.shelves

                delegate: MenuItem {
                    required property var modelData

                    text: modelData.name
                    icon.source: IconMap.source("folder")
                    onTriggered: {
                        library.moveBooksToShelf(Object.keys(page.selectedFolders),
                                                 modelData.name)
                        page.clearSelection()
                    }
                }
            }
        }

        // LibraryCoverSizeButton's popover, the kit's CoverSizeSlider.
        Popup {
            id: coverSizePopup

            parent: coverSizeButton
            x: (coverSizeButton.width - width) / 2
            y: coverSizeButton.height + Theme.popoverOffset
            // Kept inside the window, as a popover shifts away from the edge.
            margins: Theme.spacingSm
            padding: Theme.popoverPadding

            contentItem: CoverSizeSlider {
                value: library.coverWidth
                onMoved: function (value) { library.coverWidth = value }
            }
        }

        GridView {
            id: grid

            objectName: "libraryBookGrid"
            readonly property int columnSpacing: Theme.shelfGridSpacing
            readonly property int rowSpacing: Theme.shelfGridSpacing
            property string dragSource: ""
            property string dragTarget: ""
            readonly property bool reorderEnabled: library.selectedShelf !== "reading"
                                                  && !library.searchFiltered

            function clearDrag() {
                dragSource = ""
                dragTarget = ""
            }

            function bookAt(scenePosition: point, inset: real, excluded: string): string {
                const position = mapFromItem(null, scenePosition)
                if (position.x < 0 || position.x >= width
                        || position.y < 0 || position.y >= height)
                    return ""
                const pos = contentItem.mapFromItem(grid, position)
                for (let i = 0; i < count; ++i) {
                    const item = itemAtIndex(i)
                    const folder = page.displayedBooks[i] ? page.displayedBooks[i].folder : ""
                    if (item && folder !== excluded
                            && pos.x >= item.x - inset
                            && pos.x < item.x + library.coverWidth + inset
                            && pos.y >= item.y - inset
                            && pos.y < item.y + cellHeight - rowSpacing + inset)
                        return folder
                }
                return ""
            }

            function reorderAt(position: point) {
                if (!reorderEnabled || dragSource.length === 0)
                    return
                const next = bookAt(position, Theme.bookDragHitInset, dragSource)
                // ShelfView skips the target it just moved before, so that
                // the edge of a swap does not flip back and forth; but then
                // a book cannot be swapped back in the same gesture. Off every
                // other book, such as over the dragged book's new place, the
                // gesture may move before that target again.
                if (next.length === 0) {
                    dragTarget = ""
                    return
                }
                if (next !== dragTarget && library.reorderBook(dragSource, next))
                    dragTarget = next
            }

            anchors.top: toolbar.bottom
            anchors.bottom: parent.bottom
            width: parent.width
            visible: (library.smartCounts["all"] ?? 0) > 0
            clip: true
            leftMargin: Theme.spacingLg
            rightMargin: Theme.spacingLg
            topMargin: Theme.shelfHeaderTopInset
            bottomMargin: Theme.shelfHeaderTopInset
            cellWidth: library.coverWidth + grid.columnSpacing
            // The card: the framed cover, its progress strip and the title box.
            cellHeight: Theme.bookFrameHeight(Math.round((library.coverWidth - 2 * Theme.bookFrameInset)
                                                         / Theme.bookCoverAspect))
                        + Theme.bookTitleSpacing + Theme.bookTitleHeight + grid.rowSpacing
            boundsBehavior: Flickable.StopAtBounds
            model: page.displayedBooks

            ScrollBar.vertical: ScrollBar {}

            GridEntranceCue {
                id: gridEntrance

                view: grid
                keys: page.displayedBooks.map(book => book.folder)
            }

            Connections {
                target: library
                function onSelectionChanged() { grid.clearDrag() }
            }

            // Keep the grab on the view: changing the order replaces its delegates.
            DragHandler {
                id: bookDrag

                parent: grid
                target: null
                enabled: grid.reorderEnabled
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                dragThreshold: Theme.bookDragHitInset
                onActiveChanged: {
                    if (active) {
                        grid.dragSource = grid.bookAt(centroid.scenePressPosition, 0, "")
                        grid.dragTarget = ""
                        grid.reorderAt(centroid.scenePosition)
                    }
                }
                onCentroidChanged: {
                    if (active)
                        grid.reorderAt(centroid.scenePosition)
                }
                onGrabChanged: (transition, point) => {
                    if (transition === PointerDevice.UngrabExclusive) {
                        grid.reorderAt(point.scenePosition)
                        grid.clearDrag()
                    } else if (transition === PointerDevice.CancelGrabExclusive) {
                        grid.clearDrag()
                    }
                }
            }

            // LibraryShelfDetailHeader, 14 above the grid, and under it
            // LibraryShelfEmptyView, at least 280 tall, when the selection
            // has no books.
            header: Column {
                width: grid.width - 2 * Theme.spacingLg

                // LibraryShelfDetailHeader, styled as the video library's
                // content header: title2 semibold and the secondary count.
                Row {
                    width: parent.width
                    height: Theme.shelfHeaderHeight
                    spacing: Theme.spacingSm

                    StyledLabel {
                        anchors.baseline: countText.baseline
                        width: Math.min(implicitWidth, parent.width - countText.width - parent.spacing)
                        text: library.selectionTitle
                        textStyle: Theme.title2Font
                        weight: Theme.weightSemibold
                        elide: Text.ElideRight
                    }
                    StyledLabel {
                        id: countText

                        anchors.verticalCenter: parent.verticalCenter
                        text: page.displayedBooks.length
                        textStyle: Theme.title3Font
                        secondary: true
                        monospacedDigits: true
                    }
                }

                Item {
                    width: parent.width
                    height: Theme.shelfEmptyMinimumHeight
                    visible: page.displayedBooks.length === 0

                    // ContentUnavailableView.search(text:) while filtered;
                    // LibraryShelfEmptyView otherwise.
                    UnavailableView {
                        objectName: "libraryShelfEmptyView"
                        anchors.centerIn: parent
                        width: Math.min(Theme.unavailableWidth, parent.width - 2 * Theme.spacingSm)
                        symbol: library.searchFiltered ? "magnifyingglass"
                            : library.selectedShelf === "reading" ? "book"
                            : library.selectedShelf === "unshelved" ? "tray" : "folder"
                        title: library.searchFiltered ? qsTr("No Results") : qsTr("This Shelf Is Empty")
                        message: library.searchFiltered
                            ? qsTr("No results for “%1”.").arg(library.trimmedSearchQuery)
                            : library.selectedShelf === "reading"
                            ? qsTr("Titles you've started but not finished appear here.")
                            : library.selectedShelf === "unshelved"
                            ? qsTr("Everything in the library is on a shelf.")
                            : qsTr("Right-click a cover and choose Move, or use Select to move several at once.")
                    }
                }
            }

            delegate: Item {
                id: cell

                required property var modelData

                // The entrance and the reorder glide move the cell by a
                // transform only, so bookAt's cell geometry is where the card
                // lands at once.
                width: grid.cellWidth
                height: grid.cellHeight
                z: bookCard.dragSource ? 1 : 0
                opacity: cellEntrance.progress
                transform: Translate {
                    x: cellEntrance.offsetX
                    y: cellEntrance.offsetY
                }

                GridEntrance {
                    id: cellEntrance

                    key: cell.modelData.folder
                    rise: Theme.cardEntranceRise
                }

                LibraryBookCard {
                    id: bookCard

                    objectName: "libraryBookCard"
                    coverWidth: library.coverWidth
                    title: cell.modelData.title
                    cover: cell.modelData.cover
                    progress: cell.modelData.progress
                    percent: cell.modelData.percent
                    finished: cell.modelData.finished
                    chosen: page.selecting && page.selectedFolders[cell.modelData.folder] === true
                    dragSource: grid.dragSource === cell.modelData.folder
                    onClicked: {
                        if (page.selecting)
                            page.toggleSelection(cell.modelData.folder)
                        else
                            library.openBook(cell.modelData.folder)
                    }
                    onContextMenuRequested: {
                        if (!page.selecting)
                            dialogs.showBookMenu(cell.modelData.folder, cell.modelData.title)
                    }
                }
            }
        }

        UnavailableView {
            anchors.centerIn: grid
            width: Math.min(Theme.unavailableWidth, detail.width - 2 * Theme.spacingXl)
            visible: !grid.visible
            symbol: "books.vertical"
            title: qsTr("No Books")
            message: qsTr("Import an EPUB using the toolbar button to start reading.")
        }
    }

    // BookshelfFileDropTarget: at least one EPUB in the drag makes it a copy;
    // otherwise the drop is refused and no import runs.
    DropArea {
        objectName: "libraryDropArea"

        anchors.fill: parent

        onEntered: (drag) => {
            if (library.acceptsDrop(drag.urls))
                drag.accept(Qt.CopyAction)
        }
        onDropped: (drop) => {
            if (library.acceptsDrop(drop.urls)) {
                drop.accept(Qt.CopyAction)
                library.importDroppedEPUBs(drop.urls)
            }
        }
    }

    // BookshelfView's LoadingOverlay(importBooksProgress).
    LoadingOverlay {
        objectName: "libraryImportOverlay"
        messageObjectName: "libraryImportProgress"
        message: library.importProgress
        active: library.importProgress.length > 0
    }
}
