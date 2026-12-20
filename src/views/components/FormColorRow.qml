// SPDX-License-Identifier: GPL-3.0-or-later
//
// picked is forwarded from the well when its dialog is accepted.
import QtQuick
import Niratan

FormRow {
    id: row

    property color color: "transparent"

    // The object name of the colour well, for tests that drive the control.
    property alias controlName: well.objectName

    signal picked(color color)

    glyph: compact ? "paintpalette" : ""
    accessoryItem: well

    ColorWell {
        id: well

        color: row.color
        dialogTitle: row.label
        Accessible.name: row.label
        onPicked: color => row.picked(color)
    }
}
