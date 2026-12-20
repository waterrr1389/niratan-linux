// SPDX-License-Identifier: GPL-3.0-or-later
//
// One label-over-value tile of the statistics dashboard, following the metric
// tiles in Features/Bookshelf/StatisticsDashboardView.swift: a caption label
// over a semibold value with tabular digits on a tinted rounded surface. The
// value shrinks to fit rather than being cut. Every tile shares the object
// name `metricTile`, so a test can count a card's metrics without matching
// their text against the segment labels.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Niratan

ContinuousRectangle {
    id: tile

    objectName: "metricTile"
    property string label
    property string value
    // A tile with a `format` (a function from a number to its text) shows
    // `amount` through it and counts up to it, from 0 when the tile appears
    // and from what it shows when the amount changes. A negative amount (no
    // speed) or NaN shows at once; counting only runs between non-negative
    // numbers. At rest the text is format(amount) exactly; while counting the
    // number is rounded. Without a format the tile shows `value`.
    property real amount: NaN
    property var format: null

    readonly property bool counts: !!tile.format && tile.amount >= 0
    property real shownAmount: 0

    Spring on shownAmount {
        id: amountSpring

        to: tile.counts ? tile.amount : 0
        preset: Spring.Gentle
    }

    readonly property string shownText: !tile.format ? tile.value
        : tile.counts && amountSpring.running ? tile.format(Math.round(tile.shownAmount))
        : tile.format(tile.amount)

    Component.onCompleted: {
        if (tile.counts && tile.amount > 0)
            amountSpring.reset(0)
    }

    // Deferred until the spring's target has followed the amount to 0.
    onCountsChanged: {
        if (!tile.counts)
            Qt.callLater(amountSpring.snap)
    }

    implicitWidth: Theme.metricTileMinimumWidth
    implicitHeight: tileLayout.implicitHeight + 2 * Theme.metricTilePadding
    radius: Theme.metricTileRadius
    color: Theme.metricTileBackground

    ColumnLayout {
        id: tileLayout

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.metricTilePadding
        spacing: Theme.dashboardHeaderSpacing

        StyledLabel {
            Layout.fillWidth: true
            text: tile.label
            textStyle: Theme.captionFont
            secondary: true
            elide: Text.ElideRight
        }

        StyledLabel {
            Layout.fillWidth: true
            text: tile.shownText
            textStyle: Theme.title3Font
            weight: Theme.weightSemibold
            monospacedDigits: true
            maximumLineCount: 1
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: Math.round(Theme.title3Font.pixelSize * Theme.metricMinimumScale)
        }
    }
}
