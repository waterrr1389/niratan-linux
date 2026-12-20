// SPDX-License-Identifier: GPL-3.0-or-later
//
// Tab bar in the Niratan control style, after the macOS segmented control
// Mac Niratan uses for its inspector tabs: a capsule
// track holding equal segments.
import QtQuick
import QtQuick.Templates as T
import Niratan

T.TabBar {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)

    padding: Theme.tabBarPadding
    spacing: Theme.tabBarSpacing
    // Segments share the width equally, as macOS segmented controls do, so
    // the bar is as wide as its widest segment times the count.
    property int measureCount: 0

    function remeasure() {
        ++measureCount
    }

    contentWidth: {
        void measureCount
        let widest = 0
        for (let index = 0; index < count; ++index)
            widest = Math.max(widest, itemAt(index).implicitWidth)
        return widest * count + spacing * Math.max(0, count - 1)
    }

    contentItem: ListView {
        model: control.contentModel
        currentIndex: control.currentIndex
        spacing: control.spacing
        orientation: ListView.Horizontal
        boundsBehavior: Flickable.StopAtBounds
        flickableDirection: Flickable.AutoFlickIfNeeded
        snapMode: ListView.SnapToItem
        highlightMoveDuration: 0
        highlightRangeMode: ListView.ApplyRange
        preferredHighlightBegin: 40
        preferredHighlightEnd: width - 40

        // The raised capsule of the checked segment, in the list's content
        // beneath the buttons, sliding between them. The buttons draw only
        // their hover tint and focus ring.
        SlidingSelection {
            readonly property Item tab: control.itemAt(control.currentIndex)

            z: -1
            index: tab ? control.currentIndex : -1
            targetX: tab ? tab.x : 0
            targetWidth: tab ? tab.width : 0
            y: tab ? tab.y : 0
            height: tab ? tab.height : 0
            radius: height / 2
            color: Theme.segmentSelected
            border.width: Theme.hairlineWidth
            border.color: Theme.controlStroke
        }
    }

    background: ContinuousRectangle {
        implicitHeight: Theme.controlHeight
        radius: height / 2
        color: Theme.inactiveSelection
    }
}
