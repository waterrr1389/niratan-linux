// SPDX-License-Identifier: GPL-3.0-or-later
//
// The tab strip of the reader side panels, with equal-width tabs.
//
// `tabs` lists { text, icon } with SF Symbol icons. Each tab is an
// `inspectorTab` item exposing `text`, `icon`, `selected` and a clicked()
// signal; emitting clicked activates the tab, so a test can drive the strip
// without pointer coordinates.

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

Item {
    id: bar

    property var tabs: []
    property int currentIndex: 0
    signal tabActivated(int index)

    implicitHeight: row.implicitHeight + Theme.hairlineWidth

    Row {
        id: row

        x: Theme.inspectorTabBarInset
        width: bar.width - 2 * Theme.inspectorTabBarInset

        Repeater {
            id: tabs

            model: bar.tabs.length

            delegate: Item {
                id: tabItem

                required property int index

                readonly property var modelData: bar.tabs[tabItem.index]
                readonly property bool selected: bar.currentIndex === tabItem.index
                property string text: tabItem.modelData ? tabItem.modelData.text : ""
                property string icon: tabItem.modelData ? tabItem.modelData.icon : ""

                signal clicked()

                objectName: "inspectorTab"
                width: row.width / Math.max(1, bar.tabs.length)
                implicitHeight: Theme.underlineTabPaddingTop + label.implicitHeight
                                + Theme.underlineTabSpacing + Theme.underlineHeight
                height: implicitHeight

                Accessible.role: Accessible.PageTab
                Accessible.name: tabItem.text
                Accessible.selected: tabItem.selected
                Accessible.onPressAction: tabItem.clicked()

                onClicked: {
                    bar.currentIndex = tabItem.index
                    bar.tabActivated(tabItem.index)
                }

                Row {
                    id: label

                    property color tone: tabItem.selected ? Theme.fills(Ground.glass).chosenLabel
                                                         : Theme.fills(Ground.glass).textSecondary

                    Behavior on tone {
                        ColorAnimation {
                            duration: Theme.motionFast
                        }
                    }

                    x: Math.max(0, (tabItem.width - width) / 2)
                    y: Theme.underlineTabPaddingTop
                    spacing: Theme.chipGlyphSpacing

                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        name: tabItem.icon
                        size: Theme.glyphSize
                        color: label.tone
                        chosen: tabItem.selected && tabItem.Ground.glass
                    }

                    StyledLabel {
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.min(implicitWidth, tabItem.width - Theme.glyphSize
                                        - Theme.chipGlyphSpacing)
                        text: tabItem.text
                        textStyle: Theme.calloutFont
                        weight: tabItem.selected ? Theme.fills(tabItem.Ground.glass).chosenWeight
                                                 : Theme.weightRegular
                        color: label.tone
                        elide: Text.ElideRight
                        maximumLineCount: 1
                    }
                }

                TapHandler {
                    gesturePolicy: TapHandler.ReleaseWithinBounds
                    onTapped: tabItem.clicked()
                }

                HoverHandler {
                    cursorShape: Qt.PointingHandCursor
                }
            }
        }
    }

    // The selected tab's accent underline, or on glass a capsule beneath it: its edges spring apart and
    // together, so it stretches toward the new tab in flight.
    SlidingSelection {
        id: selection

        readonly property bool capsule: selection.Ground.glass
        readonly property Item tab: bar.currentIndex >= 0 && bar.currentIndex < tabs.count
                                    ? tabs.itemAt(bar.currentIndex) : null

        index: tab ? bar.currentIndex : -1
        targetX: tab ? row.x + tab.x : 0
        targetWidth: tab ? tab.width : 0
        stretches: true
        z: -1
        y: tab ? row.y + tab.y + tab.height - height - (capsule ? Theme.spacingXs : 0) : 0
        height: capsule && tab ? tab.height - Theme.spacingXs : Theme.underlineHeight
        radius: height / 2
        color: capsule ? Theme.fills(true).selected : Theme.accent
    }

    Rectangle {
        y: bar.height - height
        width: bar.width
        height: Theme.hairlineWidth
        color: Theme.separator
        opacity: Theme.underlineDividerOpacity
    }
}
