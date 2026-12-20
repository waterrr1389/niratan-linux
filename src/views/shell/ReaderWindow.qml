// SPDX-License-Identifier: GPL-3.0-or-later
//
// The reader window, following NativeMac/ReaderWindowPresenter.swift
// `makeWindow` and NativeMac/ReaderWindowGeometry.swift `minimumSize`: an
// 1100x760 window with a 720x520 minimum, titled with the open book's title,
// holding ReaderPage across the whole surface. MainWindow opens or raises this
// single window after a book opens; the back control closes it and closing
// marks the reader inactive for the statistics context. The window has no
// native menu bar, and Qt keeps no restorable frame state for it.
//
// The window is a frameless ChromeWindow, as Swift's full-size content under
// a transparent, title-less title bar: ReaderPage's top strip moves it and
// the window buttons sit at its trailing end.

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

    // In the top trailing corner over the title strip, hidden with the reader chrome in
    // focus mode (ReaderWindowChromeController.setFocusModeEnabled) on the
    // top info's motion.
    WindowButtons {
        z: 2
        anchors.right: parent.right
        anchors.rightMargin: Theme.windowButtonsInset
        y: Theme.windowButtonsInset
        framed: true
        hoverHeight: readerWindow.titleBarRoom
        shown: !readerPage.focusMode
        distance: -Theme.readerChromeSlide
        exitPreset: Spring.Smooth
    }

    onClosing: {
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
