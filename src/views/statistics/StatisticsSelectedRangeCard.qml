// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Niratan

StatisticsCard {
    id: card

    property var host
    Layout.fillWidth: true
    visible: StatisticsViewModel.hasStatistics

    StatisticsSectionHeader {
        Layout.fillWidth: true
        title: qsTr("Selected Range")
        detail: card.host.rangeTitle()
    }

    GridLayout {
        Layout.fillWidth: true
        columns: 2
        columnSpacing: Theme.dashboardTileSpacing
        rowSpacing: Theme.dashboardTileSpacing

        StatisticsMetricTile {
            Layout.fillWidth: true
            label: qsTr("Duration")
            amount: StatisticsViewModel.selectedRange.duration
            format: card.host.formatDuration
        }
        StatisticsMetricTile {
            Layout.fillWidth: true
            label: qsTr("Characters")
            amount: StatisticsViewModel.selectedRange.characters
            format: card.host.formatCharacters
        }
        StatisticsMetricTile {
            Layout.fillWidth: true
            label: qsTr("Speed")
            amount: StatisticsViewModel.selectedRange.speed
            format: card.host.formatSpeed
        }
        StatisticsMetricTile {
            Layout.fillWidth: true
            label: StatisticsViewModel.rangeMode === 3
                ? qsTr("Goal Progress") : qsTr("Days Met")
            amount: StatisticsViewModel.rangeMode === 3
                ? StatisticsViewModel.selectedRange.targetProgressPercent
                : StatisticsViewModel.selectedRange.targetDays
            format: StatisticsViewModel.rangeMode === 3
                ? card.host.formatPercent : card.host.formatDays
        }
    }
}
