// SPDX-License-Identifier: GPL-3.0-or-later
//
// The scrolling column of a source list, carrying the SourceListSelection its
// rows slide. Children declared on an instance are the column's rows; `rows`
// is that column, for row widths and for mapping positions into it. The page
// anchors and sizes the list itself.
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
    acceptedButtons: Qt.NoButton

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
