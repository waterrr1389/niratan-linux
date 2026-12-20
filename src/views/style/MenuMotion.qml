// SPDX-License-Identifier: GPL-3.0-or-later
//
// Opening and closing of a menu: it grows from the edge or corner nearest the
// point it was opened at.
//
//     MenuMotion { id: motion; menu: control }
//     transformOrigin: motion.origin
//     enter: motion.enter
//     exit: motion.exit
import QtQuick
import QtQuick.Templates as T
import Niratan

QtObject {
    id: motion

    required property T.Popup menu

    // The popup's own item, where Qt places the menu after flipping or
    // shifting it to fit the window; the requested point stays in popup.x
    // and popup.y.
    readonly property Item placed: motion.menu.background?.parent ?? null

    readonly property int origin: {
        const item = motion.placed
        const anchor = motion.menu.parent
        if (!item || !anchor)
            return T.Popup.Top
        // Dependencies: where Qt placed the menu and where it was asked to.
        void item.x
        void item.y
        void item.width
        void item.height
        const point = anchor.mapToItem(item, motion.menu.x, motion.menu.y)
        // Within a few pixels of a side counts as at it (overlaps, margins).
        const near = Theme.spacingMd
        const top = Math.abs(point.y) <= Math.abs(point.y - item.height)
        const left = point.x <= near
        const right = point.x >= item.width - near
        if (top)
            return left ? T.Popup.TopLeft : right ? T.Popup.TopRight : T.Popup.Top
        return left ? T.Popup.BottomLeft : right ? T.Popup.BottomRight : T.Popup.Bottom
    }

    readonly property Transition enter: PopupEnter {}

    // A menu closes at once: a right-click on another row while a context
    // menu faded out did not open the menu for that row, which then showed
    // the previous row's actions. A chosen action and the next menu never wait on
    // the last one.
    readonly property Transition exit: null
}
