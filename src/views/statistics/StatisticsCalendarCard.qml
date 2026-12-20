// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Reading Calendar card of the statistics dashboard, following
// `calendarSection` in Features/Bookshelf/StatisticsDashboardView.swift: one
// cell per day of the recent-year window, the selected day outlined and the
// current range tinted. The weeks scroll horizontally instead of shrinking the
// cells.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Niratan

StatisticsCard {
    id: card

    property var host
    Layout.fillWidth: true
    visible: StatisticsViewModel.hasStatistics

    readonly property string selectedKey: card.dateKey(StatisticsViewModel.selectedDate)
    readonly property string rangeStartKey: card.dateKey(StatisticsViewModel.rangeStart)
    readonly property string rangeEndKey: card.dateKey(StatisticsViewModel.rangeEnd)
    readonly property bool rangeHighlight: StatisticsViewModel.rangeMode !== 0

    function dateKey(date) {
        return date ? Qt.formatDate(date, "yyyy-MM-dd") : ""
    }

    function weekSlice(weekIndex) {
        return StatisticsViewModel.calendarDays.slice(weekIndex * 7, weekIndex * 7 + 7)
    }

    // The selected day's place in the window, and the step from one cell to
    // the next in either direction.
    readonly property int selectedIndex: StatisticsViewModel.calendarDays.findIndex(
        day => day.dateKey === card.selectedKey)
    readonly property real cellStep: Theme.calendarCellSize + Theme.calendarCellSpacing

    // The weeks fade in once per card, the first time it has days and has
    // scrolled to the selection, staggered from the first visible week. A
    // range change, a selection, a reload or a scroll never replays it.
    property bool weeksEntered: false
    // How far the selected day's week has faded in, for the outline.
    property real selectedWeekReveal: 1
    property int firstVisibleWeek: 0
    signal weeksEntrance()

    function scrollCalendarToSelection() {
        var index = StatisticsViewModel.calendarDays.findIndex(
            day => day.dateKey === card.selectedKey)
        if (index >= 0) {
            const x = Math.floor(index / 7) * (Theme.calendarCellSize + weeksRow.spacing)
            calendarScroll.contentX = Math.min(
                Math.max(0, calendarScroll.contentWidth - calendarScroll.width),
                Math.max(0, x - calendarScroll.width / 2))
        }
        if (!card.weeksEntered && StatisticsViewModel.calendarDays.length > 0) {
            card.weeksEntered = true
            card.firstVisibleWeek = Math.floor(calendarScroll.contentX
                                               / (Theme.calendarCellSize + weeksRow.spacing))
            card.weeksEntrance()
        }
    }

    // The outline appears on the selected cell rather than flying in from
    // where it was last shown.
    property bool outlineShown: false

    onSelectedIndexChanged: {
        const found = card.selectedIndex >= 0
        if (found && !card.outlineShown) {
            selectionOutline.x = Math.floor(card.selectedIndex / 7) * card.cellStep
            selectionOutline.y = card.selectedIndex % 7 * card.cellStep
            // After the springs' targets have followed the index.
            Qt.callLater(card.snapOutline)
        }
        card.outlineShown = found
    }
    // A day cell's fill: its reading tint, or the empty track.
    function cellFill(day) {
        return day.factor > 0 ? card.host.tint(Theme.accent, day.factor) : Theme.trackBackground
    }

    // While the outline rests on the selected cell it draws that cell's fill
    // under its stroke and the cell draws none, so the pair reads exactly as
    // one cell with its own border; in flight every cell keeps its fill.
    readonly property bool outlineResting: !outlineX.running && !outlineY.running

    function snapOutline() {
        outlineX.snap()
        outlineY.snap()
    }

    onSelectedKeyChanged: Qt.callLater(card.scrollCalendarToSelection)
    Component.onCompleted: {
        card.outlineShown = card.selectedIndex >= 0
        Qt.callLater(card.scrollCalendarToSelection)
    }

    Connections {
        target: StatisticsViewModel
        function onDataChanged() {
            Qt.callLater(card.scrollCalendarToSelection)
        }
        function onViewChanged() {
            Qt.callLater(card.scrollCalendarToSelection)
        }
    }

    StatisticsSectionHeader {
        Layout.fillWidth: true
        title: qsTr("Reading Calendar")
        detail: card.host.rangeTitle()
    }

    Flickable {
        id: calendarScroll
        Layout.fillWidth: true
        Layout.preferredHeight: Theme.calendarWeekHeight + Theme.calendarScrollBarRoom
        contentWidth: weeksRow.width
        contentHeight: height
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.horizontal: ScrollBar {
            policy: ScrollBar.AsNeeded
        }

        Row {
            id: weeksRow
            spacing: Theme.calendarCellSpacing

            Repeater {
                model: Math.ceil(StatisticsViewModel.calendarDays.length / 7)
                delegate: Column {
                    id: weekColumn
                    required property int index
                    spacing: Theme.calendarCellSpacing

                    // Shown at rest; the card's one entrance fades it in.
                    property real reveal: 1

                    Spring on reveal {
                        id: weekSpring

                        to: 1
                        preset: Spring.Gentle
                        delay: Math.min(Math.max(0, weekColumn.index - card.firstVisibleWeek)
                                        * Theme.motionStagger, Theme.motionStaggerLimit)
                    }

                    opacity: Math.min(1, weekColumn.reveal)
                    onRevealChanged: {
                        if (weekColumn.index === Math.floor(card.selectedIndex / 7))
                            card.selectedWeekReveal = weekColumn.reveal
                    }

                    Connections {
                        target: card
                        function onWeeksEntrance() {
                            weekSpring.reset(0)
                        }
                    }

                    Repeater {
                        model: card.weekSlice(weekColumn.index)
                        delegate: Rectangle {
                            id: dayCell
                            required property var modelData
                            width: Theme.calendarCellSize
                            height: Theme.calendarCellSize
                            radius: Theme.calendarCellRadius
                            color: dayCell.selected && card.outlineResting
                                ? "transparent" : card.cellFill(dayCell.modelData)
                            // The selected day's stroke is the sliding outline.
                            border.width: !dayCell.selected && dayCell.inRange
                                ? Theme.hairlineWidth : 0
                            border.color: card.host.tint(Theme.accent, Theme.calendarRangeOpacity)

                            readonly property bool selected:
                                dayCell.modelData.dateKey === card.selectedKey
                            readonly property bool inRange:
                                card.rangeHighlight
                                && dayCell.modelData.dateKey >= card.rangeStartKey
                                && dayCell.modelData.dateKey <= card.rangeEndKey
                            readonly property string summary: qsTr("%1: %2")
                                .arg(card.host.fullDate(dayCell.modelData.dateKey))
                                .arg(card.host.formatCharacters(dayCell.modelData.characters))
                            Accessible.role: Accessible.Button
                            Accessible.name: dayCell.summary
                            Accessible.onPressAction: StatisticsViewModel.selectCalendarDay(
                                dayCell.modelData.dateKey)
                            ToolTip.visible: dayMouse.containsMouse
                            ToolTip.delay: 400
                            ToolTip.text: dayCell.summary

                            MouseArea {
                                id: dayMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: StatisticsViewModel.selectCalendarDay(
                                    dayCell.modelData.dateKey)
                            }
                        }
                    }
                }
            }
        }

        // One outline for the selected day that slides from cell to cell,
        // above the cells and scrolling with them; it takes no input.
        Rectangle {
            id: selectionOutline

            visible: card.selectedIndex >= 0
            // Fades in with the selected day's week during the entrance.
            opacity: Math.min(1, card.selectedWeekReveal)
            width: Theme.calendarCellSize
            height: Theme.calendarCellSize
            radius: Theme.calendarCellRadius
            color: card.outlineResting && card.selectedIndex >= 0
                ? card.cellFill(StatisticsViewModel.calendarDays[card.selectedIndex])
                : "transparent"
            border.width: Theme.calendarSelectedStroke
            border.color: Theme.accent

            Spring on x {
                id: outlineX

                to: Math.floor(card.selectedIndex / 7) * card.cellStep
                preset: Spring.Snappy
            }

            Spring on y {
                id: outlineY

                to: card.selectedIndex % 7 * card.cellStep
                preset: Spring.Snappy
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.rowSpacing

        StyledLabel {
            Layout.fillWidth: true
            text: qsTr("Selected: %1").arg(card.host.fullDate(card.selectedKey))
            textStyle: Theme.calloutFont
            weight: Theme.weightSemibold
            color: Theme.accent
            elide: Text.ElideRight
        }
        StyledLabel {
            visible: !StatisticsViewModel.selectedCalendarDay.hasRecords
            text: qsTr("No reading records")
            textStyle: Theme.calloutFont
            secondary: true
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.dashboardTileSpacing

        StatisticsMetricTile {
            label: qsTr("Characters")
            amount: StatisticsViewModel.selectedCalendarDay.characters
            format: card.host.formatCharacters
            Layout.fillWidth: true
        }
        StatisticsMetricTile {
            label: qsTr("Duration")
            amount: StatisticsViewModel.selectedCalendarDay.duration
            format: card.host.formatDuration
            Layout.fillWidth: true
        }
        StatisticsMetricTile {
            label: qsTr("Books")
            amount: StatisticsViewModel.selectedCalendarDay.books
            format: card.host.formatCharacters
            Layout.fillWidth: true
        }
    }
}
