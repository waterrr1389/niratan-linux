// SPDX-License-Identifier: GPL-3.0-or-later
//
// Up and Down move the selection one section, clamped to the first and last.
// The window owns the selection, so a click or key only reports the new
// section; a click also reports itself, on the selected section too. The selected row stays accent-filled whichever list has the keyboard
// (see SourceListRow).
pragma ComponentBehavior: Bound

import QtQuick
import Niratan

Rectangle {
    id: sidebar

    property int selected: 0
    readonly property int toolbarHeight: Theme.sourceListToolbarHeight

    signal sectionSelected(int index)
    signal sectionClicked(int index)
    signal toggleRequested()

    readonly property var sections: [
        {
            title: qsTr("Home"),
            detail: qsTr("What you're in the middle of"),
            icon: "house"
        },
        {
            title: qsTr("Bookshelf"),
            detail: qsTr("Bookshelf and sync"),
            icon: "books.vertical"
        },
        {
            title: qsTr("Dictionary"),
            detail: qsTr("Dictionary search"),
            icon: "character.book.closed"
        },
        {
            title: qsTr("Video"),
            detail: qsTr("Video learning"),
            icon: "play.rectangle"
        },
        {
            title: qsTr("Settings"),
            detail: qsTr("App settings"),
            icon: "gearshape"
        }
    ]

    color: Theme.sidebarBackground

    activeFocusOnTab: true
    Accessible.role: Accessible.List
    Accessible.name: qsTr("Sections")

    Keys.onUpPressed: function (event) {
        event.accepted = true
        sidebar.sectionSelected(Math.max(0, sidebar.selected - 1))
    }

    Keys.onDownPressed: function (event) {
        event.accepted = true
        sidebar.sectionSelected(Math.min(sidebar.sections.length - 1, sidebar.selected + 1))
    }

    ToolbarButton {
        anchors.right: parent.right
        anchors.rightMargin: Theme.sourceListTitleTrailing
        y: (sidebar.toolbarHeight - height) / 2
        symbol: "sidebar.leading"
        help: qsTr("Toggle Sidebar")
        onClicked: sidebar.toggleRequested()
    }

    // The sliding selection fill, beneath the section rows.
    SourceListSelection {}

    Column {
        id: sectionList

        x: Theme.sourceListTitleInset
        y: sidebar.toolbarHeight + Theme.spacingMd
        width: sidebar.width - x - Theme.shellSectionTrailing
        spacing: Theme.sourceListRowSpacing

        SourceListCaption {
            first: true
            text: qsTr("Niratan")
        }

        Repeater {
            model: sidebar.sections

            delegate: SourceListRow {
                required property int index
                required property var modelData

                width: sectionList.width
                symbol: modelData.icon
                symbolColor: Theme.textSecondary
                title: modelData.title
                detail: modelData.detail
                selected: sidebar.selected === index
                emphasized: true
                onClicked: {
                    sidebar.forceActiveFocus()
                    sidebar.sectionSelected(index)
                    sidebar.sectionClicked(index)
                }
            }
        }
    }

    Rectangle {
        anchors.right: parent.right
        width: Theme.hairlineWidth
        height: parent.height
        color: Theme.separator
    }
}
