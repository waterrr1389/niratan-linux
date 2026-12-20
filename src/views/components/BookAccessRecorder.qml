// SPDX-License-Identifier: GPL-3.0-or-later
//
// Updates the stored access time of a book in the library each time the
// reader's book changes.
import QtQuick
import Niratan

Connections {
    required property LibraryViewModel model

    target: ReaderViewModel

    function onBookChanged() {
        model.recordBookAccess(ReaderViewModel.bookFolder)
    }
}
