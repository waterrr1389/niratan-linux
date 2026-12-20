// SPDX-License-Identifier: GPL-3.0-or-later
//
// A vertically scrolling column of sections, with an optional `header` above
// the scroll area in compact panels. Content never scrolls sideways. A
// persistent scroll bar gets its own gutter, so trailing controls never sit
// under it.
import QtQuick
import QtQuick.Controls
import Niratan

Item {
    id: scaffold

    property bool compact: false
    // Keeps the scroll bar shown while the content overflows, for floating
    // panels where it is the only sign that more lies below.
    property bool persistentScrollBar: false
    // An item shown above the scroll area, compact panels only.
    property Item header: null
    default property alias content: columnItem.data

    readonly property Flickable flickable: flick
    // The column holding the sections.
    readonly property Item column: columnItem
    readonly property ScrollBar scrollBar: bar

    // A reader side panel overrides these insets.
    property real topPadding: compact ? Theme.panelPaddingTop : Theme.formPaddingVertical
    property real bottomPadding: compact ? Theme.panelPaddingBottom : Theme.formPaddingVertical
    property real horizontalPadding: compact ? Theme.panelPaddingHorizontal
                                             : Theme.formPaddingHorizontal
    property real spacing: compact ? Theme.panelSpacing : Theme.formSpacing
    readonly property bool showsHeader: compact && header !== null
    // Sized for the hovered thumb, so the content does not reflow when the
    // pointer reaches the bar and the thumb widens.
    readonly property real scrollBarGutter: persistentScrollBar && bar.visible
        ? Theme.scrollThumbHoverWidth + bar.leftPadding + bar.rightPadding + Theme.spacingXs : 0

    function attachHeader() {
        if (header) {
            header.parent = headerSlot
            header.visible = Qt.binding(() => scaffold.showsHeader)
            header.width = Qt.binding(() => headerSlot.width)
        }
    }

    onHeaderChanged: attachHeader()
    Component.onCompleted: attachHeader()

    Item {
        id: headerSlot

        width: scaffold.width
        height: scaffold.showsHeader ? scaffold.header.height : 0
    }

    Rectangle {
        id: headerDivider

        visible: scaffold.showsHeader
        y: headerSlot.height
        width: scaffold.width
        height: visible ? Theme.hairlineWidth : 0
        color: Theme.separator
    }

    Flickable {
        id: flick

        y: headerSlot.height + headerDivider.height
        width: scaffold.width
        height: scaffold.height - y
        clip: true
        contentWidth: width
        contentHeight: columnItem.height + scaffold.topPadding + scaffold.bottomPadding
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds
        // A desktop scroll view scrolls by wheel, touchpad and scroll bar and
        // never drags with the mouse. Taking no mouse button also keeps a
        // press after a wheel scroll from being spent on stopping the scroll,
        // which left the first click on a row without effect.
        acceptedButtons: Qt.NoButton

        ScrollBar.vertical: ScrollBar {
            id: bar

            visible: flick.contentHeight > flick.height
            policy: scaffold.persistentScrollBar && visible ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded
        }

        Column {
            id: columnItem

            width: scaffold.compact
                   ? Math.max(0, flick.width - scaffold.scrollBarGutter
                                 - 2 * scaffold.horizontalPadding)
                   : Math.min(Math.max(0, flick.width - scaffold.scrollBarGutter
                                          - 2 * scaffold.horizontalPadding),
                              Theme.formMaxContentWidth)
            x: (flick.width - scaffold.scrollBarGutter - width) / 2
            y: scaffold.topPadding
            spacing: scaffold.spacing

            // Every section fills the column, so none is wider than the
            // viewport and none is skipped for having no width.
            onChildrenChanged: {
                for (const child of children)
                    child.width = Qt.binding(() => columnItem.width)
            }
        }
    }
}
