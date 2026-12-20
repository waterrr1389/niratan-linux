// SPDX-License-Identifier: GPL-3.0-or-later
//
// A Home card's caption: a glyph and a short label in the accent colour.
import QtQuick
import Niratan

Row {
    id: caption

    property string symbol
    property string text

    spacing: Theme.spacingXs

    Icon {
        anchors.verticalCenter: parent.verticalCenter
        name: caption.symbol
        size: Theme.glyphSize
        color: Theme.accent
    }

    StyledLabel {
        anchors.verticalCenter: parent.verticalCenter
        width: Math.min(implicitWidth, caption.width - Theme.glyphSize - caption.spacing)
        text: caption.text
        textStyle: Theme.subheadlineFont
        weight: Theme.weightSemibold
        color: Theme.accent
        elide: Text.ElideRight
    }
}
