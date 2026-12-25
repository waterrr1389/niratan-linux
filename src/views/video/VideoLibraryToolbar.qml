// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import Niratan
import "../icons/icon_map.js" as IconMap

Item {
    id: toolbar

    property var model
    property real toolbarInset: 0
    property real toolbarTrailingInset: 0

    // The list that scrolls beneath the row, whose groups are then glass.
    property alias view: underlay.view
    readonly property alias backdrop: underlay.backdrop

    signal addFolderRequested()

    ToolbarUnderlay {
        id: underlay
    }

    SearchBar {
        id: searchBar

        objectName: "searchBar"
        inToolbar: true
        backdrop: underlay.backdrop
        x: Theme.libraryToolbarInset + toolbar.toolbarInset
        // As glass the row lines up with the window buttons' capsule.
        y: underlay.backdrop ? (toolbar.height - height) / 2 : Theme.spacingSm
        width: Math.min(Theme.librarySearchMaximumWidth,
                       Math.max(Theme.librarySearchMinimumWidth,
                                toolbar.width * Theme.librarySearchShare))
        placeholderText: qsTr("Search Videos")
        text: toolbar.model ? toolbar.model.searchText : ""
        onTextChanged: {
            if (toolbar.model && toolbar.model.searchText !== text)
                toolbar.model.searchText = text
        }
    }

    ToolbarGroup {
        backdrop: underlay.backdrop
        anchors.right: parent.right
        anchors.rightMargin: Theme.libraryToolbarInset + toolbar.toolbarTrailingInset
        anchors.verticalCenter: searchBar.verticalCenter

        ToolbarButton {
            id: sortButton

            objectName: "sortButton"
            symbol: "arrow.up.arrow.down"
            help: qsTr("Sort Videos")
            onClicked: sortMenu.popup(sortButton, 0, sortButton.height + 4)
        }

        ToolbarButton {
            objectName: "layoutListButton"
            symbol: "list.bullet"
            help: qsTr("List")
            checkable: true
            checked: toolbar.model ? toolbar.model.layoutMode === "list" : false
            onClicked: if (toolbar.model) toolbar.model.layoutMode = "list"
        }

        ToolbarButton {
            objectName: "layoutPostersButton"
            symbol: "square.grid.2x2"
            help: qsTr("Posters")
            checkable: true
            checked: toolbar.model ? toolbar.model.layoutMode === "posters" : false
            onClicked: if (toolbar.model) toolbar.model.layoutMode = "posters"
        }

        ToolbarButton {
            id: coverSizeButton

            objectName: "coverSizeButton"
            visible: toolbar.model ? toolbar.model.layoutMode === "posters" : false
            symbol: "square.resize"
            help: qsTr("Cover Size")
            onClicked: coverSizePopup.open()
        }

        ToolbarButton {
            objectName: "refreshButton"
            symbol: "arrow.clockwise"
            help: qsTr("Refresh")
            enabled: toolbar.model ? toolbar.model.hasSources && !toolbar.model.isScanning : false
            onClicked: if (toolbar.model) toolbar.model.refreshAllSources()
        }

        ToolbarButton {
            id: addButton

            objectName: "addButton"
            symbol: "plus"
            help: qsTr("Add")
            onClicked: addMenu.popup(addButton, 0, addButton.height + 4)
        }
    }

    GlassMenu {
        id: sortMenu

        objectName: "sortMenu"

        Repeater {
            model: [
                { option: "recentPlayback", title: qsTr("Recent Playback"),
                  symbol: "clock" },
                { option: "title", title: qsTr("File Name"), symbol: "textformat" },
                { option: "modifiedDate", title: qsTr("Modified Date"), symbol: "calendar" },
                { option: "folder", title: qsTr("Folder"), symbol: "folder" }
            ]

            delegate: MenuItem {
                required property var modelData

                text: modelData.title
                icon.source: IconMap.source(modelData.symbol)
                checkable: true
                checked: toolbar.model ? toolbar.model.sortOption === modelData.option : false
                onTriggered: if (toolbar.model) toolbar.model.sortOption = modelData.option
            }
        }
    }

    GlassMenu {
        id: addMenu

        objectName: "addMenu"

        MenuItem {
            text: qsTr("Add Video Folder")
            icon.source: IconMap.source("folder.badge.plus")
            onTriggered: toolbar.addFolderRequested()
        }
    }

    // Changing the layout closes it.
    CoverSizePopup {
        id: coverSizePopup

        objectName: "coverSizePopup"
        parent: coverSizeButton
        value: toolbar.model ? toolbar.model.posterSize : Theme.videoPosterDefaultWidth
        onMoved: value => {
            if (toolbar.model)
                toolbar.model.posterSize = value
        }
    }

    Connections {
        target: toolbar.model

        function onLayoutModeChanged() {
            if (!toolbar.model || toolbar.model.layoutMode !== "posters")
                coverSizePopup.close()
        }
    }
}
