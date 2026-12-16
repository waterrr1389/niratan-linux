// SPDX-License-Identifier: GPL-3.0-or-later
//
// The video library's mode column, following
// Features/Video/VideoLibraryView.swift `VideoLibrarySidebarView.body`,
// `sidebarSelection`, `sidebarRow`, `VideoLibraryDisplayMode.libraryModes`,
// `.organizationModes`, `.sidebarSystemImage`, `.titleKey` and
// `VideoLibraryViewModel.modeCounts`.
//
// The Library section lists Continue Watching, Recent, All Videos, Unwatched,
// Finished and Favorites, then Missing only while its count is above zero or
// it is the current mode. The Organization section lists Series, Folders,
// Collections and Needs Review. Each row draws its SF Symbol through Icon,
// its title and its count as a badge only above zero. Selecting a row calls
// `model.displayMode = mode`.
//
// Out of scope: the Media Servers section and Add Media Server.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import Niratan
import "video_library_modes.js" as VideoModes

Rectangle {
    id: sidebar

    property var model
    property real toolbarInset: 0
    readonly property int toolbarHeight: Theme.sourceListToolbarHeight
    readonly property var counts: model ? model.modeCounts : ({})

    // VideoLibraryDisplayMode.libraryModes and .organizationModes.
    readonly property var libraryModes: VideoModes.libraryModes
    readonly property var organizationModes: VideoModes.organizationModes

    // One row of a mode list (sidebarRow).
    component ModeRow: SourceListRow {
        required property var modelData

        property string mode: modelData.mode

        objectName: "modeRow-" + modelData.mode
        badgeObjectName: "modeBadge-" + modelData.mode
        width: rows.width
        symbol: modelData.symbol
        title: modelData.title
        badge: sidebar.counts[modelData.mode] ?? 0
        selected: sidebar.model.displayMode === modelData.mode
        emphasized: true
        onClicked: sidebar.model.displayMode = modelData.mode
    }

    color: Theme.columnBackground
    activeFocusOnTab: true

    SourceListTitle {
        leadingInset: sidebar.toolbarInset
        text: qsTr("Video Library")
    }

    Flickable {
        id: list

        anchors.top: parent.top
        anchors.topMargin: sidebar.toolbarHeight
        anchors.bottom: parent.bottom
        width: parent.width
        contentHeight: rows.implicitHeight + Theme.spacingSm
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        ScrollBar.vertical: ScrollBar {}

        Column {
            id: rows

            x: Theme.sourceListInset
            width: Theme.insetExtent(list.width, Theme.sourceListInset)
            spacing: Theme.sourceListRowSpacing

            SourceListCaption {
                first: true
                text: qsTr("Library")
            }

            Repeater {
                model: sidebar.libraryModes

                delegate: ModeRow {}
            }

            // Missing shows only while it has items or is the current mode.
            ModeRow {
                modelData: VideoModes.missingMode
                visible: (sidebar.counts[modelData.mode] ?? 0) > 0
                         || sidebar.model.displayMode === modelData.mode
            }

            SourceListCaption {
                first: false
                text: qsTr("Organization")
            }

            Repeater {
                model: sidebar.organizationModes

                delegate: ModeRow {}
            }
        }
    }
}
