// SPDX-License-Identifier: GPL-3.0-or-later
//
// The This Week card of the statistics dashboard, following `weekSection` in
// Features/Bookshelf/StatisticsDashboardView.swift: the week's totals and the
// seven novelty chips. Weekday labels are three letters long rather than
// single-letter symbols.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Niratan

StatisticsCard {
    id: card

    property var host
    Layout.fillWidth: true
    Layout.alignment: Qt.AlignTop
    Layout.columnSpan: card.host && card.host.wideLayout ? 2 : 1
    visible: StatisticsViewModel.hasStatistics

    StatisticsSectionHeader {
        Layout.fillWidth: true
        title: qsTr("This Week")
        detail: qsTr("%1/7 days").arg(StatisticsViewModel.week.metTargetDays)
    }

    GridLayout {
        Layout.fillWidth: true
        columns: 2
        columnSpacing: Theme.dashboardTileSpacing
        rowSpacing: Theme.dashboardTileSpacing

        StatisticsMetricTile {
            Layout.fillWidth: true
            label: qsTr("Duration")
            amount: StatisticsViewModel.week.duration
            format: card.host.formatDuration
        }
        StatisticsMetricTile {
            Layout.fillWidth: true
            label: qsTr("Characters")
            amount: StatisticsViewModel.week.characters
            format: card.host.formatCharacters
        }
        StatisticsMetricTile {
            Layout.fillWidth: true
            label: qsTr("Avg Characters")
            amount: StatisticsViewModel.week.averageCharacters
            format: card.host.formatCharacters
        }
        StatisticsMetricTile {
            Layout.fillWidth: true
            label: qsTr("Speed")
            amount: StatisticsViewModel.week.speed
            format: card.host.formatSpeed
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.weekChipSpacing

        Repeater {
            model: StatisticsViewModel.week.days
            delegate: Item {
                id: chip
                required property int index
                required property var modelData
                Layout.fillWidth: true
                implicitHeight: Theme.weekChipHeight

                ContinuousRectangle {
                    anchors.fill: parent
                    radius: Theme.weekChipRadius
                    color: chip.modelData.metTarget
                        ? card.host.tint(Theme.accent, Theme.weekChipMetOpacity)
                        : Theme.metricTileBackground
                    border.width: chip.modelData.isToday ? Theme.weekChipTodayStroke : 0
                    border.color: card.host.tint(Theme.accent, Theme.weekChipTodayOpacity)
                }

                Column {
                    anchors.centerIn: parent
                    spacing: Theme.dashboardHeaderSpacing

                    StyledLabel {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: card.host.weekdayLabels[chip.index]
                        textStyle: Theme.caption2Font
                        weight: Theme.weightSemibold
                        color: chip.modelData.metTarget ? Theme.accent : Theme.textSecondary
                    }
                    StyledLabel {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: chip.modelData.percent >= 0
                            ? chip.modelData.percent + "%"
                            : "-"
                        textStyle: Theme.captionFont
                        monospacedDigits: true
                        color: chip.modelData.metTarget ? Theme.accent : Theme.textSecondary
                    }
                }
            }
        }
    }
}
