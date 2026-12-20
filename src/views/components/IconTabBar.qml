// SPDX-License-Identifier: GPL-3.0-or-later
//
// A strip of equal tabs, each a glyph above a caption, in one rounded track,
// following Features/Video/VideoInspectorView.swift `VideoInspectorTabBar`:
// caption semibold titles, the selected tab in the accent on a raised pill,
// the others secondary. A click selects at once.
//
// `tabs` lists { key, title, icon } with SF Symbol icons. Each tab item takes
// `itemName` as its object name and exposes `tab`, `title`, `icon`,
// `selected` and a clicked() signal for tests.

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

ContinuousRectangle {
    id: strip

    property var tabs: []
    property int selectedTab: 0
    property string itemName

    signal tabSelected(int tab)

    implicitHeight: 2 * Theme.tabTrackPadding + 2 * Theme.tabItemPaddingVertical
                    + Theme.tabGlyphBox + Theme.tabItemSpacing + caption.height
    radius: Theme.tabTrackRadius
    color: Theme.inactiveSelection

    FontMetrics {
        id: caption

        font.pixelSize: Theme.captionFont.pixelSize
        font.weight: Theme.weightSemibold
    }

    // The raised pill of the selected tab, sliding between tabs.
    SlidingSelection {
        readonly property Item tab: strip.selectedTab >= 0 && strip.selectedTab < tabs.count
                                    ? tabs.itemAt(strip.selectedTab) : null

        index: tab ? strip.selectedTab : -1
        targetX: tab ? tabRow.x + tab.x : 0
        targetWidth: tab ? tab.width : 0
        y: tabRow.y
        height: tab ? tab.height : 0
        radius: Theme.tabItemRadius
        color: Theme.segmentSelected
    }

    Row {
        id: tabRow

        anchors.fill: parent
        anchors.margins: Theme.tabTrackPadding
        spacing: Theme.tabTrackSpacing

        Repeater {
            id: tabs

            model: strip.tabs

            delegate: Item {
                id: tabItem

                required property int index
                required property var modelData

                readonly property string tab: modelData.key
                readonly property string title: modelData.title
                readonly property string icon: modelData.icon
                readonly property bool selected: strip.selectedTab === index
                // The glyph and caption colour, crossfading with the selection.
                property color tone: selected ? Theme.accent : Theme.textSecondary

                Behavior on tone {
                    ColorAnimation {
                        duration: Theme.motionFast
                    }
                }

                signal clicked()

                objectName: strip.itemName
                width: (strip.width - 2 * Theme.tabTrackPadding
                        - (strip.tabs.length - 1) * Theme.tabTrackSpacing) / Math.max(1, strip.tabs.length)
                height: strip.height - 2 * Theme.tabTrackPadding
                onClicked: strip.tabSelected(index)

                Column {
                    anchors.centerIn: parent
                    spacing: Theme.tabItemSpacing

                    Item {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: Theme.tabGlyphBox
                        height: Theme.tabGlyphBox

                        Icon {
                            anchors.centerIn: parent
                            name: tabItem.icon
                            size: Theme.tabGlyphSize
                            color: tabItem.tone
                        }
                    }

                    StyledLabel {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: tabItem.title
                        textStyle: Theme.captionFont
                        weight: Theme.weightSemibold
                        color: tabItem.tone
                    }
                }

                HoverHandler {
                    cursorShape: Qt.PointingHandCursor
                }

                TapHandler {
                    gesturePolicy: TapHandler.ReleaseWithinBounds
                    onTapped: tabItem.clicked()
                }
            }
        }
    }
}
