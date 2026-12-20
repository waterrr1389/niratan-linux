// SPDX-License-Identifier: GPL-3.0-or-later
//
// The trailing checkmark shared by the rows of MenuPicker's menu and of
// ListMenuPopup.
import QtQuick
import QtQuick.Templates as T
import Niratan

Icon {
    id: checkmark

    required property T.MenuItem row

    x: checkmark.row.width - width - Theme.spacingMd
    y: checkmark.row.topPadding + (checkmark.row.availableHeight - height) / 2
    size: Theme.pickerGlyphSize
    name: "checkmark"
    color: checkmark.row.highlighted ? Theme.textOnAccent : Theme.textPrimary
    visible: checkmark.row.checked
    // Pops in when its row becomes the checked one, not when the menu opens
    // (PopIn.qml).
    scale: pop.scale
    opacity: pop.opacity

    PopIn {
        id: pop

        target: checkmark
    }
}
