// SPDX-License-Identifier: GPL-3.0-or-later
//
// One row of a source list. The selected row is told by its glyph, in the
// weight of a chosen one, and its text, both in the accent, on a neutral fill.
// The look does not follow keyboard focus, so each list always shows what is
// selected in it. The fill is the list's one SourceListSelection, which the row
// finds among the children of its ancestors and reports itself to while
// selected, so the fill slides between rows; the row turns to the accent as far
// as the fill covers it. A zero badge is hidden.
//
// `editing` replaces the title with a plain text field for an inline rename:
// the glyph stays, the badge hides, and the field takes focus when it appears.
// Accepted, cancelled and focus-lost are reported to the owner, which decides
// what to commit.
import QtQuick
import QtQuick.Controls
import Niratan

Item {
    id: row

    property string symbol
    property string title
    property string detail
    property int badge: 0
    property bool selected: false
    // Names the badge for a page test; empty leaves it anonymous.
    property string badgeObjectName
    // The inline editor's state and text; see the comment above.
    property bool editing: false
    property alias editorText: editor.text
    property alias editorPlaceholderText: editor.placeholderText
    property alias editorObjectName: editor.objectName

    signal clicked()
    signal contextMenuRequested()
    signal doubleClicked()
    signal editorAccepted()
    signal editorCancelled()
    signal editorFocusLost()

    // How far the row shows the accent, 0 to 1: the share of it the list's fill
    // covers. A label turns as the sliding fill reaches it and back as the fill
    // leaves, never on its own.
    readonly property real cover: {
        const fill = row.selectionFill
        if (!fill)
            return row.selected ? 1 : 0
        if (!fill.visible || fill.parent === null || row.height <= 0)
            return 0
        // Summed rather than mapped, to follow the rows as they are laid out:
        // the fill need not move with them.
        let top = 0
        for (let item = row; item && item !== fill.parent; item = item.parent)
            top += item.y
        const overlap = Math.min(top + row.height, fill.y + fill.height) - Math.max(top, fill.y)
        // The text sits mid-row, so it turns over the middle of the overlap
        // (a smoothstep across its middle third) rather than mixing colours
        // while the fill only grazes the row.
        const share = Math.max(0, Math.min(1, 3 * overlap / row.height - 1))
        return share * share * (3 - 2 * share)
    }
    readonly property color textColor: row.towardChosen(Theme.textPrimary)
    readonly property color secondaryColor: row.towardChosen(Theme.textSecondary)

    function towardChosen(normal: color): color {
        const amount = row.cover
        const chosen = Theme.chosenAccent
        return Qt.rgba(normal.r + (chosen.r - normal.r) * amount,
                       normal.g + (chosen.g - normal.g) * amount,
                       normal.b + (chosen.b - normal.b) * amount,
                       normal.a + (chosen.a - normal.a) * amount)
    }

    // The list's selection fill, found on first use.
    property SourceListSelection selectionFill: null

    function findSelectionFill(): SourceListSelection {
        for (let item = row.parent; item; item = item.parent) {
            for (const child of item.children) {
                if (child instanceof SourceListSelection)
                    return child
            }
        }
        return null
    }

    function reportSelection() {
        if (!selectionFill)
            selectionFill = findSelectionFill()
        if (!selectionFill)
            return
        if (row.selected && row.visible)
            selectionFill.claim(row)
        else
            selectionFill.release(row)
    }

    onSelectedChanged: reportSelection()
    onVisibleChanged: reportSelection()
    Component.onCompleted: reportSelection()
    Component.onDestruction: {
        if (selectionFill)
            selectionFill.release(row)
    }

    implicitWidth: 180
    implicitHeight: row.detail.length > 0 ? 40 : 28

    Accessible.role: Accessible.ListItem
    Accessible.name: row.title
    Accessible.selectable: true
    Accessible.selected: row.selected

    // The hover tint stays on the row, under no selection fill: it fades in
    // over motionHover and out a little slower.
    ContinuousRectangle {
        id: hoverTint

        readonly property bool shown: hover.hovered && !row.selected

        anchors.fill: parent
        radius: Theme.rowRadius
        color: Theme.hoverTint
        visible: opacity > 0

        HoverFade {
            target: hoverTint
            shown: hoverTint.shown
        }
    }

    HoverHandler {
        id: hover
    }

    // One handler for the left button, since two cannot share the grab of one
    // press. A double click starts the rename, while every click still selects at
    // once (tapped is not held back for a possible second click).
    TapHandler {
        gesturePolicy: TapHandler.ReleaseWithinBounds
        onTapped: row.clicked()
        onDoubleTapped: row.doubleClicked()
    }

    TapHandler {
        acceptedButtons: Qt.RightButton
        gesturePolicy: TapHandler.ReleaseWithinBounds
        onTapped: row.contextMenuRequested()
    }

    // Tight insets so "Currently Reading" and a two-digit badge fit the
    // 176 px minimum of the bookshelf's shelf column.
    Icon {
        id: glyph

        x: 6
        anchors.verticalCenter: parent.verticalCenter
        size: 16
        name: row.symbol
        chosen: row.selected
        color: row.secondaryColor
    }

    Column {
        anchors.left: glyph.right
        anchors.leftMargin: 6
        anchors.right: badgeText.visible ? badgeText.left : parent.right
        anchors.rightMargin: 5
        anchors.verticalCenter: parent.verticalCenter
        spacing: 1

        Text {
            width: parent.width
            visible: !row.editing
            text: row.title
            color: row.textColor
            font.pixelSize: Theme.fontBody
            elide: Text.ElideRight
        }

        TextField {
            id: editor

            width: parent.width
            visible: row.editing
            background: null
            padding: 0
            leftPadding: 0
            rightPadding: 0
            topPadding: 0
            bottomPadding: 0
            color: row.textColor
            font.pixelSize: Theme.fontBody
            selectByMouse: true
            activeFocusOnTab: false

            onVisibleChanged: {
                if (visible)
                    Qt.callLater(forceActiveFocus)
            }
            onActiveFocusChanged: {
                if (!activeFocus && visible)
                    row.editorFocusLost()
            }
            onAccepted: row.editorAccepted()
            Keys.onEscapePressed: event => {
                row.editorCancelled()
                event.accepted = true
            }
        }

        Text {
            width: parent.width
            visible: row.detail.length > 0 && !row.editing
            text: row.detail
            color: row.secondaryColor
            font.pixelSize: Theme.fontCaption
            elide: Text.ElideRight
        }
    }

    Text {
        id: badgeText

        objectName: row.badgeObjectName
        anchors.right: parent.right
        anchors.rightMargin: 6
        anchors.verticalCenter: parent.verticalCenter
        visible: row.badge > 0 && !row.editing
        text: row.badge
        color: row.secondaryColor
        font.pixelSize: Theme.fontCallout
        font.features: { "tnum": 1 }
    }
}
