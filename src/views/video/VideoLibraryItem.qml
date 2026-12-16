// SPDX-License-Identifier: GPL-3.0-or-later
//
// The part a video library list row and poster card share, following
// Features/Video/VideoLibraryView.swift `VideoLibraryRowView`,
// `VideoLibraryPosterCardView` and `VideoThumbnailImageView.task(id:)`: the
// row data and the values read from it, the thumbnail request of a created or
// recycled item, and the clicks. A left click opens the item; a right click
// asks for its context menu at the pointer.

import QtQuick

Item {
    id: libraryItem

    property var rowData
    // The page's published file: URL for this item, from the view model's map.
    property string thumbnailUrl: ""
    property bool selected: false

    readonly property string rowID: rowData ? rowData.id : ""
    readonly property string displayTitle: rowData ? rowData.displayTitle : ""
    readonly property var playback: rowData && rowData.playback ? rowData.playback : null
    readonly property bool hasPlayback: playback !== null
    readonly property bool isFinished: playback ? playback.finished === true : false
    readonly property real progress: playback && playback.progress !== undefined
                                     ? playback.progress : 0
    readonly property bool isFavorite: rowData && rowData.metadata
                                       ? rowData.metadata.isFavorite === true : false

    signal clicked()
    signal contextMenuRequested(point position)
    // VideoThumbnailImageView.task(id:): a created item asks once.
    signal thumbnailRequested()

    Component.onCompleted: {
        if (libraryItem.rowID.length > 0)
            libraryItem.thumbnailRequested()
    }

    // A recycled delegate asks for its new item (thumbnailTaskID).
    onRowIDChanged: {
        if (libraryItem.rowID.length > 0)
            libraryItem.thumbnailRequested()
    }

    TapHandler {
        gesturePolicy: TapHandler.ReleaseWithinBounds
        onTapped: libraryItem.clicked()
    }

    TapHandler {
        gesturePolicy: TapHandler.ReleaseWithinBounds
        acceptedButtons: Qt.RightButton
        onTapped: (eventPoint) => libraryItem.contextMenuRequested(eventPoint.position)
    }
}
