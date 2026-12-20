// SPDX-License-Identifier: GPL-3.0-or-later
//
// Past week: one bar per day of the seven ending today
// (HomeViewModel.pastWeek), scaled to the week's busiest day, today's in the
// accent and the others in the neutral track fill, each over its
// weekday. A day without reading keeps a stub. The chart takes whatever
// height the card's row gives it. A click opens Statistics.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Niratan

HomeCard {
    id: card

    property var days: []
    readonly property int maximum: card.days.reduce(
        (largest, day) => Math.max(largest, day.characters ?? 0), 0)

    symbol: "chart.bar.xaxis"
    caption: qsTr("Past Week")
    fillsHeight: true

    RowLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: Theme.homeWeekChartHeight
        spacing: Theme.spacingXs

        Repeater {
            model: card.days

            delegate: ColumnLayout {
                id: day

                required property var modelData

                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: Theme.spacingXs

                Item {
                    id: slot

                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    Rectangle {
                        anchors.bottom: parent.bottom
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: Math.min(Theme.homeWeekBarWidth, slot.width)
                        height: card.maximum > 0
                            ? Theme.homeWeekBarMinimumHeight + (slot.height - Theme.homeWeekBarMinimumHeight)
                              * (day.modelData.characters ?? 0) / card.maximum
                            : Theme.homeWeekBarMinimumHeight
                        radius: Theme.homeWeekBarRadius
                        color: day.modelData.isToday ? Theme.accent : Theme.trackBackground
                    }
                }

                StyledLabel {
                    Layout.alignment: Qt.AlignHCenter
                    text: day.modelData.weekday ?? ""
                    textStyle: Theme.captionFont
                    secondary: true
                }
            }
        }
    }
}
