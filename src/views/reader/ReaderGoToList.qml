// SPDX-License-Identifier: GPL-3.0-or-later
//
// The list of a Go to tab, inset from the panel's sides.

import QtQuick
import Niratan

InspectorList {
    anchors.fill: parent
    anchors.leftMargin: Theme.readerListInset
    // The scroll bar sits in this margin, beside the rows.
    rightMargin: Theme.readerListInset
    bottomMargin: Theme.readerListBottomInset
    spacing: Theme.readerListSpacing
}
