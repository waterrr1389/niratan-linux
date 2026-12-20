// SPDX-License-Identifier: GPL-3.0-or-later
//
// The list of a Go to tab (ReaderGoToView.swift chaptersTab, highlightsTab
// and searchTab), inset from the panel's sides and bottom.

import QtQuick
import Niratan

InspectorList {
    anchors.fill: parent
    anchors.leftMargin: Theme.readerListInset
    anchors.rightMargin: Theme.readerListInset
    anchors.bottomMargin: Theme.readerListBottomInset
    spacing: Theme.readerListSpacing
}
