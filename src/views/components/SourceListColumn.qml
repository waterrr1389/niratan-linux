// SPDX-License-Identifier: GPL-3.0-or-later
//
// The scrolling column of a macOS sidebar-style List, as the settings section
// rail, the shelf sidebar and the video library sidebar draw it: rows stacked
// sourceListRowSpacing apart, inset sourceListInset from both edges, with a
// little room below the last row, a vertical scroll bar and no overscroll.
// It carries the list's SourceListSelection, which its rows slide.
// Children declared on an instance are the column's rows; `rows` is that
// column, for row widths and for mapping positions into it. The page anchors
// and sizes the list itself.
import QtQuick
import QtQuick.Controls
import Niratan

Flickable {
    id: list

    default property alias rowData: rowColumn.data
    readonly property Column rows: rowColumn

    contentHeight: rowColumn.implicitHeight + Theme.spacingSm
    clip: true
    boundsBehavior: Flickable.StopAtBounds

    ScrollBar.vertical: ScrollBar {}

    // Beneath the rows, scrolling and clipping with them.
    SourceListSelection {}

    Column {
        id: rowColumn

        x: Theme.sourceListInset
        width: list.width - 2 * Theme.sourceListInset
        spacing: Theme.sourceListRowSpacing
    }
}
