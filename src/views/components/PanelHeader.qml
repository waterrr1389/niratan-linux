// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Niratan

Item {
    id: header

    property string title
    property string subtitle
    // What the close button floats over, where it may be glass; see GlassPlate.
    property Item backdrop: null
    // How far the titles have scrolled away with the content beneath, for a page
    // whose close button stays.
    property real titlesScrolled: 0
    readonly property Item closeButton: close
    default property alias accessory: accessoryRow.data

    signal closeRequested()

    width: parent ? parent.width : implicitWidth
    implicitWidth: 2 * Theme.panelHeaderPaddingHorizontal + titles.implicitWidth
                   + Theme.panelHeaderSpacing + trailing.implicitWidth
    implicitHeight: Theme.panelHeaderPaddingTop + Math.max(titles.implicitHeight, trailing.implicitHeight)
                    + Theme.panelHeaderPaddingBottom

    Column {
        id: titles

        x: Theme.panelHeaderPaddingHorizontal
        y: Theme.panelHeaderPaddingTop + (content.height - height) / 2 - header.titlesScrolled
        width: Math.max(0, trailing.x - Theme.panelHeaderSpacing - x)
        spacing: Theme.panelHeaderTitleSpacing

        StyledLabel {
            objectName: "inspectorTitle"
            width: titles.width
            text: header.title
            textFormat: Text.PlainText
            textStyle: Theme.title3Font
            weight: Theme.weightSemibold
            elide: Text.ElideRight
        }

        StyledLabel {
            visible: header.subtitle !== ""
            width: titles.width
            text: header.subtitle
            textFormat: Text.PlainText
            textStyle: Theme.captionFont
            secondary: true
            elide: Text.ElideRight
        }
    }

    // The content band between the paddings, which both sides centre in.
    Item {
        id: content

        y: Theme.panelHeaderPaddingTop
        width: header.width
        height: header.height - Theme.panelHeaderPaddingTop - Theme.panelHeaderPaddingBottom
    }

    Row {
        id: trailing

        x: header.width - Theme.panelHeaderPaddingHorizontal - width
        y: Theme.panelHeaderPaddingTop + (content.height - height) / 2
        spacing: Theme.panelHeaderSpacing

        Row {
            id: accessoryRow

            visible: children.length > 0
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.panelHeaderSpacing
        }

        FloatingButton {
            id: close

            objectName: "inspectorCloseButton"
            backdrop: header.backdrop
            anchors.verticalCenter: parent.verticalCenter
            icon: "xmark"
            diameter: Theme.closeButtonDiameter
            iconSize: Theme.closeButtonGlyph
            accessibleName: qsTr("Close")
            onClicked: header.closeRequested()
        }
    }
}
