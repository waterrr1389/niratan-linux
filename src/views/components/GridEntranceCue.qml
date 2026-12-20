// SPDX-License-Identifier: GPL-3.0-or-later
//
// Moves a grid's cards when its contents change, from one record of the
// contents (`keys`, the cards' keys in display order) and the layout. Each
// card holds a GridEntrance carrying its key; a view delegate may hold one
// card (a GridView cell) or several (a ListView row of posters), found in
// child order.
//
// - enterAll() (another shelf, list or mode) plays a staggered entrance of
//   every card whose delegate is in the viewport; enterNew() (a new search
//   result) only of those whose key was not in the previous contents, so the
//   cards that stay are at rest. The n-th entering card in display order is
//   held back n stagger steps.
// - With `glides` (a GridView with one card per delegate and one key per
//   model index), a reorder, the same keys in another order, glides each
//   moved delegate
//   from where it was drawn to its new cell. Where it was drawn is its old
//   cell, computed from its old index in the current layout (a resize or a
//   cell size change never changes the keys, so it never glides), so
//   a book coming from outside the viewport still comes from the right side;
//   or, while an earlier glide is still in flight, the place it is drawn at
//   on screen, so a second reorder never makes it jump.
// Both take effect on the next frame, once the view has laid out its new
// delegates. Delegates the view creates later (scrolling, its cache buffer)
// and every other change of `keys` (import, delete, rename, resize, cover
// size) stay at rest.
import QtQuick
import Niratan

Item {
    id: cue

    // A GridView or ListView: anything with count and itemAtIndex().
    required property var view
    property var keys: []
    property bool glides: true

    // The contents before the change.
    property var shownKeys: ({})
    property var shownOrder: []
    // The motion waiting for the next frame, and for a glide each key's
    // starting place: an old index, or a drawn position.
    property int pending: GridEntranceCue.Pending.None
    property var glideFrom: ({})
    // While glides run, where each key is drawn, updated every frame.
    property bool tracking: false
    property var drawn: ({})

    enum Pending {
        None,
        All,
        New,
        Glide
    }

    function enterAll() {
        pending = GridEntranceCue.Pending.All
    }

    function enterNew() {
        if (pending === GridEntranceCue.Pending.None)
            pending = GridEntranceCue.Pending.New
    }

    function remember() {
        const known = {}
        for (const key of keys)
            known[key] = true
        shownKeys = known
        shownOrder = keys.slice()
    }

    // The same keys in another order.
    function isReorder(): bool {
        if (keys.length !== shownOrder.length)
            return false
        let moved = false
        for (let index = 0; index < keys.length; ++index) {
            if (shownKeys[keys[index]] !== true)
                return false
            moved = moved || keys[index] !== shownOrder[index]
        }
        return moved
    }

    // The GridEntrance items inside a delegate, in child order.
    function entrancesOf(item: Item, found: var): var {
        for (const child of item.children) {
            if (child instanceof GridEntrance)
                found.push(child)
            else
                cue.entrancesOf(child, found)
        }
        return found
    }

    // A delegate's own GridEntrance, a direct child (the glide's case).
    function entranceOf(item: Item): GridEntrance {
        for (const child of item.children) {
            if (child instanceof GridEntrance)
                return child
        }
        return null
    }

    // Where a cell of `index` lies, from a laid-out delegate of index
    // `reference` at `origin`, as the GridView flows its cells.
    function cellAt(index: int, reference: int, origin: point): point {
        const columns = Math.max(1, Math.floor(view.width / view.cellWidth))
        return Qt.point(origin.x + (index % columns - reference % columns) * view.cellWidth,
                        origin.y + (Math.floor(index / columns) - Math.floor(reference / columns))
                        * view.cellHeight)
    }

    function enter() {
        const top = view.contentY
        const bottom = top + view.height
        let order = 0
        for (let index = 0; index < view.count; ++index) {
            const item = view.itemAtIndex(index)
            if (!item || item.y + item.height <= top || item.y >= bottom)
                continue
            for (const entrance of cue.entrancesOf(item, [])) {
                if (pending === GridEntranceCue.Pending.New && shownKeys[entrance.key] === true)
                    continue
                entrance.play(order)
                ++order
            }
        }
    }

    function glide() {
        let reference = -1
        let origin = Qt.point(0, 0)
        for (let index = 0; index < view.count; ++index) {
            const item = view.itemAtIndex(index)
            const entrance = item ? cue.entranceOf(item) : null
            if (!entrance)
                continue
            if (reference < 0) {
                reference = index
                origin = Qt.point(item.x, item.y)
            }
            const from = glideFrom[keys[index]]
            if (from === undefined)
                continue
            const start = from.index !== undefined ? cue.cellAt(from.index, reference, origin) : from
            if (start.x !== item.x || start.y !== item.y) {
                entrance.glide(start.x - item.x, start.y - item.y)
                tracking = true
            }
        }
    }

    function track() {
        const places = {}
        let moving = false
        for (let index = 0; index < view.count; ++index) {
            const item = view.itemAtIndex(index)
            const entrance = item ? cue.entranceOf(item) : null
            if (!entrance)
                continue
            places[keys[index]] = Qt.point(item.x + entrance.glideX, item.y + entrance.glideY)
            moving = moving || entrance.gliding
        }
        drawn = places
        tracking = moving
        if (!moving)
            drawn = {}
    }

    function settle() {
        if (pending === GridEntranceCue.Pending.Glide) {
            glide()
        } else if (pending !== GridEntranceCue.Pending.None) {
            enter()
            remember()
        }
        pending = GridEntranceCue.Pending.None
        glideFrom = {}
        if (tracking)
            track()
    }

    onKeysChanged: {
        if (pending !== GridEntranceCue.Pending.None)
            return
        if (glides && isReorder()) {
            const from = {}
            for (let index = 0; index < shownOrder.length; ++index) {
                const key = shownOrder[index]
                from[key] = drawn[key] ?? { index: index }
            }
            glideFrom = from
            pending = GridEntranceCue.Pending.Glide
        }
        remember()
    }
    Component.onCompleted: remember()

    // afterAnimating comes after the frame's polish, which lays out the new
    // delegates, and before that frame is drawn.
    Connections {
        target: cue.Window.window
        enabled: cue.pending !== GridEntranceCue.Pending.None || cue.tracking

        function onAfterAnimating() {
            cue.settle()
        }
    }
}
