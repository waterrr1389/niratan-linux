// SPDX-License-Identifier: GPL-3.0-or-later
pragma ComponentBehavior: Bound

import QtCore
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import Niratan
import "../icons/icon_map.js" as IconMap

Item {
    id: dialogs

    required property LibraryViewModel model

    signal bulkDeleted()
    // What a sync did, for the page to show; a skipped one does not report.
    signal synced(string message)
    signal wordsRequested(string title)

    property string folder
    property string bookTitle
    // The shelf the book is on, read on every popup: the Move submenu marks
    // it and disables it.
    property string currentBookShelf

    function showBookMenu(folder, title) {
        dialogs.folder = folder
        dialogs.bookTitle = title
        dialogs.currentBookShelf = dialogs.model.shelfForBook(folder)
        dialogs.placeSyncEntry()
        dialogs.placeExportEntry()
        bookMenu.popup()
    }

    // Present only when the book stores an EPUB name, between Rename and
    // Delete. It is inserted afresh for each popup.
    property QtObject exportEntry: null

    function placeExportEntry() {
        bookMenu.currentIndex = -1
        if (dialogs.exportEntry)
            bookMenu.removeItem(dialogs.exportEntry)
        dialogs.exportEntry = null
        if (!dialogs.model.canExportBook(dialogs.folder))
            return
        const item = exportItemComponent.createObject(dialogs) as MenuItem
        bookMenu.insertItem(bookMenu.count - 1, item)
        dialogs.exportEntry = item
    }

    Component {
        id: exportItemComponent

        MenuItem {
            objectName: "bookExportItem"

            text: qsTr("Export")
            icon.source: IconMap.source("square.and.arrow.up")
            onTriggered: {
                exportDialog.folder = dialogs.folder
                // selectedFile names the file a save dialog proposes; the
                // deprecated currentFile does not reach every dialog backend.
                exportDialog.selectedFile = dialogs.exportPath(dialogs.folder)
                exportDialog.open()
            }
        }
    }

    // One ッツ Sync entry, chosen by syncMode, right after Move. Each popup
    // removes the previous entry and inserts a freshly created one: a row
    // detached from the menu and inserted again stays undrawn and deaf to the
    // pointer, and a hidden row inside a closed menu is not laid out again when
    // its height changes.
    property QtObject syncEntry: null

    function placeSyncEntry() {
        // The menu may still be open on the entry being replaced; drop the
        // selection so removing that row does not move it in a loop.
        bookMenu.currentIndex = -1
        if (dialogs.syncEntry instanceof Menu) {
            // Removing a submenu row does not close the submenu itself.
            const previous = dialogs.syncEntry as Menu
            previous.close()
            bookMenu.removeMenu(previous)
        } else if (dialogs.syncEntry)
            bookMenu.removeItem(dialogs.syncEntry)
        dialogs.syncEntry = null
        if (!SyncSettingsViewModel.enabled || SyncSettingsViewModel.provider !== "ttu")
            return
        if (SyncSettingsViewModel.syncMode === "Manual") {
            const menu = syncMenuComponent.createObject(dialogs) as Menu
            bookMenu.insertMenu(1, menu)
            dialogs.syncEntry = menu
        } else {
            const item = syncItemComponent.createObject(dialogs) as MenuItem
            bookMenu.insertItem(1, item)
            dialogs.syncEntry = item
        }
    }

    function confirmBulkDelete(folders) {
        bulkDeleteDialog.folders = folders
        bulkDeleteDialog.open()
    }

    // writableLocation already returns a file URL; the name is encoded so a
    // title holding '#' or '?' stays part of the path.
    function exportPath(folder) {
        const downloads = StandardPaths.writableLocation(StandardPaths.DownloadLocation).toString()
        const directory = downloads.length > 0
            ? downloads
            : StandardPaths.writableLocation(StandardPaths.HomeLocation).toString()
        return directory + "/" + encodeURIComponent(dialogs.model.exportBaseName(folder) + ".epub")
    }

    Component {
        id: syncItemComponent

        MenuItem {
            objectName: "bookSyncItem"

            text: qsTr("Sync")
            icon.source: IconMap.source("arrow.triangle.2.circlepath")
            onTriggered: SyncSettingsViewModel.syncBook(dialogs.folder, "")
        }
    }

    Component {
        id: syncMenuComponent

        GlassMenu {
            objectName: "bookSyncMenu"

            title: qsTr("Sync")
            icon.source: IconMap.source("arrow.triangle.2.circlepath")

            MenuItem {
                text: qsTr("Import")
                icon.source: IconMap.source("arrow.down")
                onTriggered: SyncSettingsViewModel.syncBook(dialogs.folder, "import")
            }
            MenuItem {
                text: qsTr("Export")
                icon.source: IconMap.source("arrow.up")
                onTriggered: SyncSettingsViewModel.syncBook(dialogs.folder, "export")
            }
        }
    }

    GlassMenu {
        id: bookMenu

        objectName: "bookMenu"
        width: Theme.libraryMenuWidth

        GlassMenu {
            title: qsTr("Move")
            icon.source: IconMap.source("folder")

            MenuItem {
                text: qsTr("None")
                icon.source: IconMap.source("tray")
                checked: dialogs.currentBookShelf === ""
                enabled: !checked
                onTriggered: dialogs.model.moveBookToShelf(dialogs.folder, "")
            }

            Repeater {
                model: dialogs.model.shelves

                delegate: MenuItem {
                    required property var modelData

                    text: modelData.name
                    icon.source: IconMap.source("folder")
                    checked: dialogs.currentBookShelf === modelData.name
                    enabled: !checked
                    // The move rebuilds these rows, so the menu closes first.
                    onTriggered: {
                        const shelf = modelData.name
                        bookMenu.dismiss()
                        dialogs.model.moveBookToShelf(dialogs.folder, shelf)
                    }
                }
            }
        }
        MenuItem {
            objectName: "bookWordsItem"
            text: qsTr("Words to Learn First…")
            icon.source: IconMap.source("character.book.closed.ja")
            onTriggered: dialogs.wordsRequested(dialogs.bookTitle)
        }
        MenuItem {
            text: qsTr("Mark Read")
            icon.source: IconMap.source("checkmark")
            enabled: dialogs.model.isLocalBook(dialogs.folder)
            onTriggered: markReadDialog.open()
        }
        MenuItem {
            text: qsTr("Rename")
            icon.source: IconMap.source("character.cursor.ibeam.ja")
            onTriggered: renameDialog.open()
        }
        MenuItem {
            text: qsTr("Delete")
            icon.source: IconMap.source("trash")
            onTriggered: deleteDialog.open()
        }
    }

    AlertDialog {
        id: renameDialog

        title: qsTr("Rename")
        hasField: true
        selectFieldOnOpen: true
        fieldPlaceholder: qsTr("Title")
        acceptText: qsTr("Save")
        rejectText: qsTr("Cancel")

        onAboutToShow: renameDialog.fieldText = dialogs.bookTitle
        onAccepted: dialogs.model.renameBook(dialogs.folder, renameDialog.fieldText.trim())
    }

    AlertDialog {
        id: deleteDialog

        title: qsTr("Delete \"%1\"?").arg(dialogs.bookTitle)
        message: qsTr("Your place and highlights in this book are deleted too. Your reading statistics are kept.")
        acceptText: qsTr("Delete")
        acceptDestructive: true
        rejectText: qsTr("Cancel")
        onAccepted: dialogs.model.deleteBook(dialogs.folder)
    }

    AlertDialog {
        id: markReadDialog

        title: qsTr("Mark \"%1\" as read?").arg(dialogs.bookTitle)
        message: qsTr("Your place in the book moves to the end.")
        acceptText: qsTr("Mark Read")
        rejectText: qsTr("Cancel")
        onAccepted: dialogs.model.markRead(dialogs.folder)
    }

    FileDialog {
        id: exportDialog

        objectName: "bookExportDialog"
        property string folder

        title: qsTr("Export EPUB")
        fileMode: FileDialog.SaveFile
        nameFilters: [qsTr("EPUB books (*.epub)")]
        defaultSuffix: "epub"
        onAccepted: dialogs.model.exportBook(exportDialog.folder, exportDialog.selectedFile)
    }

    LoadingOverlay {
        message: qsTr("Syncing…")
        active: SyncSettingsViewModel.syncing
    }

    AlertDialog {
        id: syncErrorDialog

        title: qsTr("Sync Failed")
        message: SyncSettingsViewModel.syncError
        onClosed: SyncSettingsViewModel.clearSyncError()
    }

    Connections {
        target: SyncSettingsViewModel

        function onSyncErrorChanged() {
            if (SyncSettingsViewModel.syncError !== "")
                syncErrorDialog.open()
        }

        // An answer to a conflict reloads the shown progress.
        function onConflictResolved() {
            dialogs.model.refresh()
        }

        function onSyncFinished(kind, title, characterCount) {
            const messages = [
                qsTr("%1 is already synced").arg(title),
                qsTr("Synced %1 from ッツ\n%2 characters").arg(title).arg(characterCount),
                qsTr("Synced %1 to ッツ\n%2 characters").arg(title).arg(characterCount)
            ]
            if (kind < 0 || kind >= messages.length)
                return
            // An import changes the shown progress.
            if (kind === 1)
                dialogs.model.refresh()
            dialogs.synced(messages[kind])
        }
    }

    // A reading progress conflict found by the bookshelf Sync entry or by a
    // reader window's close asks here (SyncSettingsViewModel).
    SyncConflictDialog {
        active: SyncSettingsViewModel.hasConflict && SyncSettingsViewModel.conflictPlace === "library"
        bookTitle: SyncSettingsViewModel.conflictTitle
        localProgress: SyncSettingsViewModel.conflictLocalProgress
        localDate: SyncSettingsViewModel.conflictLocalDate
        remoteProgress: SyncSettingsViewModel.conflictRemoteProgress
        remoteDate: SyncSettingsViewModel.conflictRemoteDate
        onKeepThisDevice: SyncSettingsViewModel.keepThisDevice()
        onUseOtherDevice: SyncSettingsViewModel.useOtherDevice()
        onDecideLater: SyncSettingsViewModel.decideLater()
    }

    AlertDialog {
        id: bulkDeleteDialog

        property var folders: []

        readonly property bool single: bulkDeleteDialog.folders.length === 1

        title: single ? qsTr("Delete 1 Book?")
                      : qsTr("Delete %1 Books?").arg(bulkDeleteDialog.folders.length)
        message: single
            ? qsTr("Your place and highlights in this book are deleted too. Your reading statistics are kept.")
            : qsTr("Your place and highlights in these books are deleted too. Your reading statistics are kept.")
        acceptText: qsTr("Delete")
        acceptDestructive: true
        rejectText: qsTr("Cancel")
        onAccepted: {
            for (const folder of bulkDeleteDialog.folders)
                dialogs.model.deleteBook(folder)
            dialogs.bulkDeleted()
        }
    }
}
