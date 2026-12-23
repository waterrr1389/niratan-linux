// SPDX-License-Identifier: GPL-3.0-or-later
//
// Runs an action once for a double click. For a button that saves or deletes at
// once and stays, or leaves another like it, under the pointer: a list whose
// rows move up as one is removed, say. The list or the page holds the guard,
// as a row's own button is gone by the second click.
//
//     ClickGuard { id: once }
//     onClicked: once.run(() => list.removed(row.term))
import QtQuick

QtObject {
    id: guard

    // When the last action ran, in ms.
    property real ranAt: 0

    function run(action: var): void {
        const now = Date.now()
        if (now - guard.ranAt < Application.styleHints.mouseDoubleClickInterval)
            return
        guard.ranAt = now
        action()
    }
}
