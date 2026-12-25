// SPDX-License-Identifier: GPL-3.0-or-later
//
// MainWindow opens or raises this single window after a book opens; closing it
// marks the reader inactive for the statistics context. Qt keeps no restorable
// frame state for it.

import QtQuick
import Niratan

ChromeWindow {
    id: readerWindow

    objectName: "readerWindow"
    width: Theme.readerWindowWidth
    height: Theme.readerWindowHeight
    minimumWidth: Theme.readerWindowMinimumWidth
    minimumHeight: Theme.readerWindowMinimumHeight
    visible: false
    title: ReaderViewModel.title
    surfaceColor: Theme.windowBackground

    ReaderPage {
        id: readerPage

        anchors.fill: parent

        onBackRequested: readerWindow.close()
    }

    // In the top trailing corner over the title strip, hidden with the reader
    // chrome in focus mode, on the top info's motion.
    WindowButtons {
        z: 2
        anchors.right: parent.right
        anchors.rightMargin: Theme.windowButtonsInset
        y: Theme.windowButtonsInset
        framed: true
        backdrop: readerPage.cornerBackdrop
        // The Gallery holds pictures rather than text.
        textHeavy: readerPage.activeTool !== "gallery"
        hoverHeight: readerWindow.titleBarRoom
        shown: !readerPage.focusMode
        distance: -Theme.readerChromeSlide
    }

    onClosing: {
        // First, so the sync below sends the position it stops at.
        readerPage.pauseAudiobook()
        ReaderViewModel.setReaderActive(false)
        // flushAutoSync: a close after a bookmark write exports through the
        // sync model; prepareForClose consumes the pending export so a later
        // close without another write sends nothing.
        const folder = ReaderViewModel.bookFolder
        const edited = ReaderViewModel.bookmarkEdited
        ReaderViewModel.prepareForClose()
        if (folder.length > 0)
            SyncSettingsViewModel.syncReaderClose(folder, edited)
    }
}
