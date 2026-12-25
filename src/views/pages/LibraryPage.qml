// SPDX-License-Identifier: GPL-3.0-or-later
//
// While selecting, the search field hides but keeps its query and filter, so
// Done returns to them. Search matches the display and stored titles after the
// shelf's sort; a filtered shelf allows no cover reordering.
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
    // Settings on the form that holds the Jiten account.
    signal jitenSettingsRequested()

    // Room the window asks for at the toolbar row's leading edge, where its
    // sidebar toggle floats while the sidebar is collapsed.
    property real toolbarInset: 0
    // Room the window asks for at the toolbar row's trailing end, where its
    // window buttons sit.
    property real toolbarTrailingInset: 0
    // Whether the covers scroll beneath the toolbar row, whose groups are then
    // glass.
    readonly property bool coversBeneath: InterfaceGlass.style > 0 && grid.visible
                                          && page.GraphicsInfo.api !== GraphicsInfo.Software
    readonly property alias toolbarBackdrop: underlay.backdrop
    readonly property int toolbarHeight: Theme.sourceListToolbarHeight
    // Raised by the window each time the reader closes; the shelf then
    // reloads the progress the reader saved.
    property int readerCloses: 0

    onReaderClosesChanged: library.refresh()

    property bool selecting: false
    property var selectedFolders: ({})
    readonly property int selectedCount: Object.keys(page.selectedFolders).length

    // The view model's search result, read once for the grid, its header count,
    // the empty state and drag hits.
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
            // Move and Delete act on every selected book, so none stays
            // selected out of sight.
            page.selectedFolders = ({})
        }

        function onSearchQueryChanged() {
            gridEntrance.enterNew()
        }

        function onImportSkipped(message: string) {
            syncNotice.show(message)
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
        onSynced: message => syncNotice.show(message)
        onWordsRequested: title => wordsPanel.showBook(title, library.miningSource(dialogs.folder))
    }

    JitenWordsPanel {
        id: wordsPanel

        onSettingsRequested: page.jitenSettingsRequested()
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

            z: 1
            width: parent.width
            height: page.toolbarHeight

            ToolbarUnderlay {
                id: underlay

                view: page.coversBeneath ? grid : null
            }

            // The selection toolbar's Done is a toolbar item like the groups
            // on the trailing side.
            ToolbarGroup {
                backdrop: underlay.backdrop
                x: Theme.spacingLg
                anchors.verticalCenter: parent.verticalCenter
                visible: page.selecting

                ToolbarButton {
                    objectName: "selectionDoneButton"
                    text: qsTr("Done")
                    font.weight: Theme.weightSemibold
                    onClicked: page.clearSelection()
                }
            }

            // The query stays while selecting even though the field is not part
            // of the selection toolbar.
            SearchBar {
                id: searchBar

                objectName: "librarySearchBar"
                fieldObjectName: "librarySearchField"
                inToolbar: true
                backdrop: underlay.backdrop
                x: Theme.spacingLg
                anchors.verticalCenter: parent.verticalCenter
                // The window buttons' capsule leaves a narrow window less room.
                readonly property real room: underlay.backdrop
                    ? pageTools.x - searchBar.x - Theme.spacingSm : Theme.librarySearchMaximumWidth
                width: Math.min(Theme.librarySearchMaximumWidth,
                                Math.max(Theme.librarySearchMinimumWidth,
                                         Math.min(searchBar.room,
                                                  toolbar.width * Theme.librarySearchShare)))
                visible: !page.selecting
                placeholderText: qsTr("Search Books")
                text: library.searchQuery
                onTextChanged: {
                    if (library.searchQuery !== text)
                        library.searchQuery = text
                }
            }

            ToolbarGroup {
                id: pageTools

                backdrop: underlay.backdrop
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
                backdrop: underlay.backdrop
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

        GlassMenu {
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

        GlassMenu {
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
                    // The move rebuilds these rows, so the menu closes first.
                    onTriggered: {
                        const shelf = modelData.name
                        moveMenu.dismiss()
                        library.moveBooksToShelf(Object.keys(page.selectedFolders), shelf)
                        page.clearSelection()
                    }
                }
            }
        }

        CoverSizePopup {
            id: coverSizePopup

            parent: coverSizeButton
            value: library.coverWidth
            onMoved: value => library.coverWidth = value
        }

        GridView {
            id: grid

            objectName: "libraryBookGrid"
            acceptedButtons: Qt.NoButton
            readonly property int columnSpacing: Theme.shelfGridSpacing
            readonly property int rowSpacing: Theme.shelfGridSpacing
            // The part of the view beneath the toolbar row.
            readonly property int underlap: page.coversBeneath ? page.toolbarHeight : 0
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
                        || position.y < underlap || position.y >= height)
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
                // The target just moved before is skipped, so that the edge of
                // a swap does not flip back and forth; but then a book cannot
                // be swapped back in the same gesture. Off every other book,
                // such as over the dragged book's new place, the gesture may
                // move before that target again.
                if (next.length === 0) {
                    dragTarget = ""
                    return
                }
                if (next === dragTarget)
                    return
                const others = () => page.displayedBooks.map(book => book.folder)
                    .filter(folder => folder !== dragSource).join("\n")
                const before = others()
                if (!library.reorderBook(dragSource, next))
                    return
                dragTarget = next
                // Out of Recent or Title the first move shows the stored
                // Manual order. The books under the pointer are then others
                // than the user aimed at, so the drag ends with that move.
                if (others() !== before)
                    clearDrag()
            }

            anchors.top: page.coversBeneath ? parent.top : toolbar.bottom
            anchors.bottom: parent.bottom
            width: parent.width
            visible: (library.smartCounts["all"] ?? 0) > 0
            clip: true
            leftMargin: Theme.spacingLg
            rightMargin: Theme.spacingLg
            topMargin: grid.underlap + Theme.shelfHeaderTopInset
            bottomMargin: Theme.shelfHeaderTopInset
            cellWidth: library.coverWidth + grid.columnSpacing
            // The card: the framed cover, its progress strip and the title box.
            cellHeight: Theme.bookFrameHeight(Math.round((library.coverWidth - 2 * Theme.bookFrameInset)
                                                         / Theme.bookCoverAspect))
                        + Theme.bookTitleSpacing + Theme.bookTitleHeight + grid.rowSpacing
            boundsBehavior: Flickable.StopAtBounds

            // The shelf, search and sort of the books last shown.
            property string shownPlace

            // A new model puts the view back at its top. The books of the same
            // place keep the scroll position, and so does a drag, whose first
            // move also changes the sort to Manual: books that moved away
            // under the pointer would take the next move.
            function showBooks() {
                const place = [library.selectedShelf, library.trimmedSearchQuery,
                               library.sortOption].join("\n")
                const keep = grid.dragSource.length > 0 || place === grid.shownPlace
                const scrolled = grid.contentY - grid.originY
                grid.shownPlace = place
                grid.model = page.displayedBooks
                grid.forceLayout()
                const top = grid.originY - grid.topMargin
                const bottom = grid.originY + grid.contentHeight + grid.bottomMargin - grid.height
                grid.contentY = keep ? Math.max(top, Math.min(grid.originY + scrolled, bottom)) : top
            }

            Component.onCompleted: showBooks()

            Connections {
                target: page
                function onDisplayedBooksChanged() { grid.showBooks() }
            }

            ScrollBar.vertical: ScrollBar {
                topPadding: Theme.scrollBarPadding + grid.underlap
            }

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
            // Not beneath the toolbar row, whose buttons and title bar would lose
            // their presses to it.
            Item {
                parent: grid
                z: -1
                anchors.fill: parent
                anchors.topMargin: grid.underlap

                DragHandler {
                    id: bookDrag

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
            }

            // The detail header, 14 above the grid, and under it the empty state, at
            // least 280 tall, when the selection has no books.
            header: Column {
                width: grid.width - 2 * Theme.spacingLg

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

    // At least one EPUB in the drag makes it a copy; otherwise the drop is
    // refused and no import runs.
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

    // Above the import's card while that shows.
    PageNotice {
        id: syncNotice

        anchors.bottomMargin: Theme.spacingXl
                              + (importStatus.visible ? importStatus.height + Theme.spacingSm : 0)
    }

    ImportStatus {
        id: importStatus

        objectName: "libraryImportStatus"
        text: library.importProgress
        onCancelRequested: library.cancelImport()
    }
}
