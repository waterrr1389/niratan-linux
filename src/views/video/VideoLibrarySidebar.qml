// SPDX-License-Identifier: GPL-3.0-or-later
//
// Missing, and the modes nothing in the application can fill, are listed only
// while there is something to show or they are the current mode.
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

    readonly property var libraryModes: VideoModes.libraryModes
    readonly property var organizationModes: VideoModes.organizationModes

    component ModeRow: SourceListRow {
        required property var modelData

        property string mode: modelData.mode

        objectName: "modeRow-" + modelData.mode
        badgeObjectName: "modeBadge-" + modelData.mode
        width: list.rows.width
        symbol: modelData.symbol
        title: modelData.title
        badge: sidebar.counts[modelData.mode] ?? 0
        selected: sidebar.model.displayMode === modelData.mode
        tinted: true
        onClicked: sidebar.model.displayMode = modelData.mode
    }

    color: Theme.columnBackground
    activeFocusOnTab: true

    SourceListTitle {
        leadingInset: sidebar.toolbarInset
        text: qsTr("Video Library")
    }

    SourceListColumn {
        id: list

        anchors.top: parent.top
        anchors.topMargin: sidebar.toolbarHeight
        anchors.bottom: parent.bottom
        width: parent.width

        SourceListCaption {
            first: true
            text: qsTr("Library")
        }

        Repeater {
            model: sidebar.libraryModes

            delegate: ModeRow {
                visible: VideoModes.isOffered(modelData, sidebar.counts, sidebar.model.displayMode)
            }
        }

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

            delegate: ModeRow {
                visible: VideoModes.isOffered(modelData, sidebar.counts, sidebar.model.displayMode)
            }
        }
    }
}
