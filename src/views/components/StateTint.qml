// SPDX-License-Identifier: GPL-3.0-or-later
//
// The press and hover tint laid over a button's background, in the
// background's shape: pressTint while down, else hoverTint while hovered.
// Shared by the style's Button, FormButton and MenuPicker.
import QtQuick
import QtQuick.Templates as T
import Niratan

Rectangle {
    id: tint

    required property T.AbstractButton button

    anchors.fill: parent
    radius: (parent as Rectangle).radius
    color: tint.button.down ? Theme.pressTint : tint.button.hovered ? Theme.hoverTint : "transparent"
}
