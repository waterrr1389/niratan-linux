// SPDX-License-Identifier: GPL-3.0-or-later
//
// Records the book the reader opened as the library's latest access, as
// NativeReaderView.swift (loadBook) does, for any page that holds a
// LibraryViewModel: each time the reader's book changes, the library updates
// that book's stored access time.
import QtQuick
import Niratan

Connections {
    required property LibraryViewModel model

    target: ReaderViewModel

    function onBookChanged() {
        model.recordBookAccess(ReaderViewModel.bookFolder)
    }
}
