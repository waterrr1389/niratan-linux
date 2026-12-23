// SPDX-License-Identifier: GPL-3.0-or-later
//
// The reader's side panels: as tall as the page, above the bottom controls.

import QtQuick
import Niratan

SidePanel {
    id: panel

    // Extra room above the panel, for the window buttons over its corner.
    property real topInset: 0

    anchors.top: parent.top
    anchors.bottom: parent.bottom
    anchors.topMargin: Theme.readerPanelInset + panel.topInset
    anchors.bottomMargin: Theme.readerPanelInset
    edgeInset: Theme.readerPanelInset
    contentInset: Theme.panelHeaderPaddingHorizontal
    radius: Theme.readerSidePanelRadius
    color: Theme.cardBackground
    border.width: Theme.readerSidePanelStrokeWidth
    border.color: Theme.readerSidePanelStroke
}
