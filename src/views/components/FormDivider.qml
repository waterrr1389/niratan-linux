// SPDX-License-Identifier: GPL-3.0-or-later
//
// The line between two rows, inset on both sides as far as a row's content.
// Kit rows never draw their own dividers.
import QtQuick
import Niratan

Rectangle {
    id: divider

    readonly property Item section: FormSections.enclosingSection(parent)
    readonly property bool compact: section ? (section as FormSection).compact : false

    x: compact ? Theme.compactRowPadding : Theme.rowPadding
    width: parent ? parent.width - 2 * x : 0
    implicitHeight: Theme.hairlineWidth
    color: Theme.separator
}
