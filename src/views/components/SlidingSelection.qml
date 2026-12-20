// SPDX-License-Identifier: GPL-3.0-or-later
//
// One selection indicator for a row of items (a segmented picker's capsule,
// a tab strip's pill or underline) that slides and resizes horizontally to
// the selected item instead of each item drawing its own. Its user styles
// the Rectangle and places it beneath the items, and binds `index` to the
// selected index (-1 for none) and `targetX` and `targetWidth` to that
// item's x and width in this item's parent's coordinates; y and height are
// the user's too.
//
// Motion: only a change of `index` slides; both edges spring on Snappy, or
// with `stretches` the edge in the direction of travel on Snappy and the
// other on Smooth, so the indicator stretches in flight and settles at the
// new item's width. A second change mid-flight retargets from where it is.
// Any other change of the target (the first layout, a resize, a title that
// changes width) moves it at once, as does the first placement after no
// selection. With no selection it hides at once.
import QtQuick
import Niratan

ContinuousRectangle {
    id: selection

    property int index: -1
    property real targetX: 0
    property real targetWidth: 0
    // The leading and trailing edges travel on different springs.
    property bool stretches: false

    // The two edges, each owned by its spring.
    property real leftEdge
    property real rightEdge

    // The index the edges were last placed for, -1 when none was.
    property int placedIndex: -1
    // True from an index change until the edges come to rest: a target
    // change meanwhile (the new item's geometry arriving, a resize) keeps
    // springing instead of jumping.
    property bool sliding: false
    property bool movingRight: true

    function place() {
        if (index < 0) {
            placedIndex = -1
            sliding = false
            return
        }
        if (index !== placedIndex) {
            sliding = placedIndex >= 0
            placedIndex = index
            if (sliding) {
                movingRight = targetX >= leftEdge
                Qt.callLater(selection.settle)
            }
        }
        leftSpring.to = targetX
        rightSpring.to = targetX + Math.max(0, targetWidth)
        if (!sliding) {
            leftSpring.snap()
            rightSpring.snap()
        }
    }

    // Ends a slide whose target has not moved (or has already arrived), so
    // a later layout change is not taken for a slide.
    function settle() {
        if (!leftSpring.running && !rightSpring.running)
            sliding = false
    }

    Spring on leftEdge {
        id: leftSpring

        preset: selection.stretches && selection.movingRight ? Spring.Smooth : Spring.Snappy
        onRunningChanged: selection.settle()
    }

    Spring on rightEdge {
        id: rightSpring

        preset: selection.stretches && !selection.movingRight ? Spring.Smooth : Spring.Snappy
        onRunningChanged: selection.settle()
    }

    onIndexChanged: place()
    onTargetXChanged: place()
    onTargetWidthChanged: place()
    Component.onCompleted: place()

    x: leftEdge
    width: Math.max(0, rightEdge - leftEdge)
    visible: index >= 0
}
