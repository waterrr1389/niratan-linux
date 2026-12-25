// SPDX-License-Identifier: GPL-3.0-or-later
//
// `rowType` and `rowId` identify the choice for the page; clicked is emitted
// on a tap. A disabled row is dimmed and takes no hover or taps.

import QtQuick
import Niratan

Item {
    id: row

    property string rowType: ""
    property int rowId: 0
    property string title: ""
    property string detail: ""
    property bool selected: false
    readonly property bool hovered: hover.hovered

    signal clicked()

    width: parent ? parent.width : implicitWidth
    opacity: row.enabled ? 1 : Theme.disabledOpacity
    implicitWidth: content.implicitWidth + 2 * Theme.compactRowPadding
    implicitHeight: Math.max(Theme.compactRowMinHeight, content.implicitHeight + 2 * Theme.rowWrappedPadding)

    StateTint {
        hovered: row.hovered
        pressed: tap.pressed
    }

    HoverHandler {
        id: hover

        cursorShape: Qt.PointingHandCursor
    }

    TapHandler {
        id: tap

        gesturePolicy: TapHandler.ReleaseWithinBounds
        onTapped: row.clicked()
    }

    Column {
        id: content

        x: Theme.compactRowPadding
        width: check.x - Theme.compactRowSpacing - x
        anchors.verticalCenter: parent.verticalCenter
        spacing: Theme.rowSubtitleSpacing

        StyledLabel {
            width: parent.width
            text: row.title
            textStyle: Theme.calloutFont
            weight: row.selected ? Theme.weightSemibold : Theme.weightRegular
            elide: Text.ElideMiddle
        }

        StyledLabel {
            width: parent.width
            visible: row.detail.length > 0
            text: row.detail
            textStyle: Theme.captionFont
            secondary: true
            elide: Text.ElideRight
        }
    }

    Icon {
        id: check

        x: row.width - Theme.compactRowPadding - width
        anchors.verticalCenter: parent.verticalCenter
        visible: row.selected
        name: "checkmark"
        size: Theme.glyphSize
        color: Theme.fills(Ground.glass).chosen
    }
}
