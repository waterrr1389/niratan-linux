// SPDX-License-Identifier: GPL-3.0-or-later
//
// Today: the characters and reading time of the statistics day as the
// dashboard's counting metric tiles, the daily goal's progress and target,
// and the cards mined today with the reading streak (HomeViewModel.today,
// todayMinedCards). A click opens Statistics. With reading statistics off
// the card says so and links to the setting instead, and opens nothing.
import QtQuick
import QtQuick.Layouts
import Niratan

HomeCard {
    id: card

    property bool statisticsEnabled: false
    property var today: ({})
    property int minedCards: 0

    signal settingsRequested()

    interactive: card.statisticsEnabled
    symbol: "chart.bar.xaxis"
    caption: qsTr("Today")

    GridLayout {
        Layout.fillWidth: true
        visible: card.statisticsEnabled
        columns: width >= 2 * Theme.metricTileMinimumWidth + columnSpacing ? 2 : 1
        columnSpacing: Theme.dashboardTileSpacing
        rowSpacing: Theme.dashboardTileSpacing

        StatisticsMetricTile {
            Layout.fillWidth: true
            label: qsTr("Characters")
            amount: card.today.characters ?? 0
            format: value => StatisticsFormat.characters(value)
        }

        StatisticsMetricTile {
            Layout.fillWidth: true
            label: qsTr("Duration")
            amount: card.today.duration ?? 0
            format: value => StatisticsFormat.duration(value)
        }
    }

    RowLayout {
        Layout.fillWidth: true
        visible: card.statisticsEnabled
        spacing: Theme.spacingSm

        ProgressTrack {
            Layout.fillWidth: true
            value: (card.today.targetPercent ?? 0) / 100
        }

        StyledLabel {
            text: qsTr("Goal: %1").arg(card.today.targetText ?? "")
            textStyle: Theme.captionFont
            secondary: true
            monospacedDigits: true
        }
    }

    StyledLabel {
        Layout.fillWidth: true
        visible: card.statisticsEnabled
        text: qsTr("Mined today: %1").arg(card.minedCards)
        textStyle: Theme.captionFont
        secondary: true
        elide: Text.ElideRight
    }

    StyledLabel {
        readonly property int streak: card.today.streak ?? 0

        Layout.fillWidth: true
        visible: card.statisticsEnabled
        text: qsTr("Streak: %1").arg(streak === 1 ? qsTr("1 day") : qsTr("%1 days").arg(streak))
        textStyle: Theme.captionFont
        secondary: true
        elide: Text.ElideRight
    }

    StyledLabel {
        Layout.fillWidth: true
        visible: !card.statisticsEnabled
        text: qsTr("Reading statistics are off")
        textStyle: Theme.calloutFont
        secondary: true
        wrapMode: Text.Wrap
    }

    LinkButton {
        objectName: "homeStatisticsSettingsLink"
        visible: !card.statisticsEnabled
        text: qsTr("Turn On in Settings")
        onClicked: card.settingsRequested()
    }
}
