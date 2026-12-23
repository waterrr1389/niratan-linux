// SPDX-License-Identifier: GPL-3.0-or-later
//
// Laid over a repeater's rows, it lets a row be dragged by its handle: each
// other row the pointer enters emits moved(). The area holds the grab because
// every move rebuilds the rows; a press outside a handle passes through to the
// row's controls. The rows carry `reorderKey` and `reorderHandle`.
import QtQuick

MouseArea {
    id: area

    required property Repeater rows
    // The page's scroll area, which clips the rows a drag may target.
    required property Flickable flickable

    property string source
    // The row last moved onto, while the pointer is still over it.
    property string target
    property bool dragging: false
    // Scene points, so a wheel scroll under a still pointer retargets the
    // drag.
    property point start
    property point pointer

    // The row `source` takes the place of the row `target`.
    signal moved(string source, string target)

    anchors.fill: parent
    preventStealing: true
    cursorShape: area.dragging ? Qt.ClosedHandCursor : undefined

    // The row under a point of the area, if the point is visible.
    function rowAt(x, y) {
        if (!area.contains(Qt.point(x, y))
                || !area.flickable.contains(area.mapToItem(area.flickable, x, y)))
            return null
        for (let index = 0; index < area.rows.count; ++index) {
            const row = area.rows.itemAt(index)
            if (row && y >= row.y && y < row.y + row.height)
                return row
        }
        return null
    }

    function track() {
        if (!area.dragging)
            return
        const local = area.mapFromItem(null, area.pointer.x, area.pointer.y)
        const row = area.rowAt(local.x, local.y)
        const key = row ? row.reorderKey : area.source
        if (key === area.source) {
            // Off the last target, which may now be entered again.
            area.target = ""
        } else if (key !== area.target) {
            area.target = key
            area.moved(area.source, key)
        }
    }

    function follow(mouse) {
        area.pointer = area.mapToItem(null, mouse.x, mouse.y)
        if (!area.dragging && Math.hypot(area.pointer.x - area.start.x,
                                         area.pointer.y - area.start.y)
                >= Application.styleHints.startDragDistance)
            area.dragging = true
        area.track()
    }

    function finish() {
        area.source = ""
        area.target = ""
        area.dragging = false
    }

    onPressed: mouse => {
        const row = area.rowAt(mouse.x, mouse.y)
        const handle = row ? row.reorderHandle : null
        if (!handle || !handle.contains(area.mapToItem(handle, mouse.x, mouse.y))) {
            mouse.accepted = false
            return
        }
        area.source = row.reorderKey
        area.start = area.mapToItem(null, mouse.x, mouse.y)
    }
    onPositionChanged: mouse => area.follow(mouse)
    // The release point counts once more.
    onReleased: mouse => {
        area.follow(mouse)
        area.finish()
    }
    onCanceled: area.finish()

    Connections {
        target: area.flickable
        enabled: area.dragging

        function onContentYChanged() {
            area.track()
        }
    }
}
