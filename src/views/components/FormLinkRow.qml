// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import Niratan

FormRow {
    id: row

    property url url

    signal clicked()

    accessoryItem: arrow
    clickable: true

    Accessible.role: Accessible.Link
    Accessible.name: label

    onTapped: {
        Qt.openUrlExternally(url)
        clicked()
    }

    Icon {
        id: arrow

        name: "arrow.up.right"
        size: Theme.footnoteFont.pixelSize
        color: Theme.textTertiary
    }
}
