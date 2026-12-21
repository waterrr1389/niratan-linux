// SPDX-License-Identifier: GPL-3.0-or-later
//
// The selection fill of a source list (SourceListRow), drawn once per list and
// sliding between rows instead of each row filling itself, as a macOS source
// list moves its selection. It is Theme.selectionFill while the selected row is
// emphasized, the light accent tint while it is tinted and the grey inactive
// selection otherwise, in the row's shape.
//
// Place one in the list's scrolled content beneath the rows (SourceListColumn
// carries its own); every SourceListRow finds the nearest one among the
// children of its ancestors and reports itself while it is selected and
// visible, so a list only says which row is selected and whether it is
// emphasized.
//
// Motion: y and height spring (Snappy) when the selection moves to another
// row or the selected row moves inside the list; x and width follow the row at
// once. The first placement after no row was selected (a list created, shown
// again, or filled late) lands at rest, and stays so until the next frame has
// laid the rows out. With no selected row nothing is drawn, at once.
import QtQuick
import Niratan

ContinuousRectangle {
    id: selection

    // The selected row, or null; set through claim and release only.
    property SourceListRow target: null
    // False from a fresh placement until a frame has laid the rows out, so
    // positioning the rows for the first time does not slide the fill.
    property bool armed: false
    property real targetY: 0
    property real targetHeight: 0
    // 1 while the fill is the emphasized one, 0 while it is the grey inactive
    // selection, fading with the colour; rows tint their text by it.
    property real accentLevel: target !== null && target.emphasized ? 1 : 0

    // The target and its ancestors below the fill's parent, whose geometry
    // places the fill, and the handler connected to them.
    property var watched: []
    readonly property var placer: () => selection.place()

    function claim(row: SourceListRow) {
        if (target === row)
            return
        if (target === null)
            armed = false
        unwatch()
        target = row
        watch()
        place()
    }

    // A row that stops being selected lets go only after the current event
    // has been handled, so the row selected in the same change takes over
    // in flight instead of starting from rest. The fill hides at once anyway.
    function release(row: SourceListRow) {
        if (target === row)
            staleCheck.restart()
    }

    function dropStale() {
        if (target !== null && (!target.selected || !target.visible)) {
            unwatch()
            target = null
        }
    }

    function watch() {
        const items = []
        for (let item = target; item && item !== selection.parent; item = item.parent) {
            item.xChanged.connect(placer)
            item.yChanged.connect(placer)
            item.widthChanged.connect(placer)
            item.heightChanged.connect(placer)
            items.push(item)
        }
        watched = items
    }

    function unwatch() {
        for (const item of watched) {
            if (!item)
                continue
            item.xChanged.disconnect(placer)
            item.yChanged.disconnect(placer)
            item.widthChanged.disconnect(placer)
            item.heightChanged.disconnect(placer)
        }
        watched = []
    }

    function place() {
        if (target === null || selection.parent === null)
            return
        const origin = target.mapToItem(selection.parent, 0, 0)
        x = origin.x
        width = target.width
        targetY = origin.y
        targetHeight = target.height
    }

    visible: target !== null && target.selected && target.visible
    radius: Theme.rowRadius
    color: target === null ? Theme.inactiveSelection
           : target.emphasized ? Theme.selectionFill
           : target.tinted ? Theme.tintedSelection : Theme.inactiveSelection

    Spring on y {
        to: selection.targetY
        preset: Spring.Snappy
        enabled: selection.armed
    }

    Spring on height {
        to: selection.targetHeight
        preset: Spring.Snappy
        enabled: selection.armed
    }

    Behavior on color {
        enabled: selection.armed

        ColorAnimation {
            duration: Theme.motionFast
        }
    }

    Behavior on accentLevel {
        enabled: selection.armed

        NumberAnimation {
            duration: Theme.motionFast
        }
    }

    // Runs on the next pass of the event loop and dies with the fill.
    Timer {
        id: staleCheck

        interval: 0
        onTriggered: selection.dropStale()
    }

    // afterAnimating comes after the frame's polish, which lays the rows out.
    Connections {
        target: selection.Window.window
        enabled: !selection.armed && selection.target !== null

        function onAfterAnimating() {
            selection.armed = true
        }
    }

    Component.onDestruction: unwatch()
}
