// SPDX-License-Identifier: GPL-3.0-or-later
//
// The main window's section sidebar, following
// NativeMac/NativeMacSidebarView.swift `body`, and
// NativeMac/NativeMacSection.swift `allCases`, `title`, `detail` and
// `systemImage`. There is no manga (`book.pages`) row. Home, the dashboard
// section, is the first row. There is no brand image inside the window: a
// source-list caption "Niratan" stands over the rows.
//
// The column runs the window's full height on the sidebar tone. Its top row is
// the window toolbar's sidebar part, holding the sidebar toggle at its
// trailing edge as the macOS toolbar does; below it sit the caption and the
// section rows, 16 from the leading edge as the List's content margin puts
// them: a secondary 16 px glyph, the title and the caption detail.
//
// The list takes keyboard focus like a SwiftUI List(selection:): Up and Down
// move the selection one section, clamped to the first and last. The window
// owns the selection, so a click or key only reports the new section. The
// selected row is always accent-filled, whichever list has the keyboard (see
// SourceListRow).
pragma ComponentBehavior: Bound

import QtQuick
import Niratan

Rectangle {
    id: sidebar

    property int selected: 0
    readonly property int toolbarHeight: Theme.sourceListToolbarHeight

    signal sectionSelected(int index)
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
