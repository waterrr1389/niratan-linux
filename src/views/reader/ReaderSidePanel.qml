// SPDX-License-Identifier: GPL-3.0-or-later
//
// The floating reader side-panel surface follows
// NativeMac/NativeReaderView.swift NativeReaderSidePanel. ReaderPage keeps the
// leading panel 440 px wide and sizes the trailing panel through
// Theme.readerSidePanelWidth. The card spans the available height, has a 20 px
// radius and a 0.7 px primary hairline, and never takes space from the
// chapter. The page only places it (edge, width and the open x, 12 px from
// its edge) and says whether it is requested; the panel spans the page's
// height inside the same inset, slides in from its edge and fades on one
// Spring.Smooth, and hosts the panel content.
//
// Glass is a solid surface, so the panel draws no shadow.

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

ContinuousRectangle {
    id: panel

    default property alias content: contentItem.data

    // Qt.LeftEdge or Qt.RightEdge, for the rounded edge that meets the page.
    property int edge: Qt.LeftEdge
    // Whether the page shows this panel now.
    property bool requested: false
    // Extra room above the panel, for the window buttons over its corner.
    property real topInset: 0

    anchors.top: parent.top
    anchors.bottom: parent.bottom
    anchors.topMargin: Theme.readerPanelInset + topInset
    anchors.bottomMargin: Theme.readerPanelInset
    // x is the open position and the slide lives in the translate offset,
    // so a window resize never retargets the animation. One spring drives
    // the slide from its edge and the fade, so closing or reopening halfway
    // turns around from where the panel is. A closing panel keeps its
    // content until it has faded and takes no input meanwhile.
    opacity: Math.min(1, reveal.progress)
    visible: panel.requested || reveal.progress > 0
    enabled: panel.requested
    transform: [
        RevealTranslate {
            id: reveal

            shown: panel.requested
            enterPreset: Spring.Smooth
            exitPreset: Spring.Smooth
        },
        Translate {
            x: (1 - reveal.progress) * (panel.edge === Qt.LeftEdge
                                        ? -(panel.width + Theme.readerPanelInset)
                                        : panel.width + Theme.readerPanelInset)
        }
    ]

    radius: Theme.readerSidePanelRadius
    color: Theme.cardBackground
    border.width: Theme.readerSidePanelStrokeWidth
    border.color: Theme.readerSidePanelStroke

    // The panel is an opaque surface above the bottom controls: content takes
    // input first, and hover, clicks and wheel it does not use stop here
    // instead of reaching the tool buttons or the chapter underneath.
    InputShield {}

    Item {
        id: contentItem
        anchors.fill: parent
    }
}
