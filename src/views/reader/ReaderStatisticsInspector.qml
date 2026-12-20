// SPDX-License-Identifier: GPL-3.0-or-later
//
// The panel floats over the chapter, and the reader stays a statistics tracking
// context while it is open. models/statistics/reader_statistics.h formats every
// value, so this file only lays them out.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Niratan

ColumnLayout {
    id: inspector

    signal closeRequested()

    readonly property var stats: ReaderViewModel.statisticsInspector || ({})
    readonly property var sessionPeriod: stats.session ? stats.session : ({})
    readonly property var todayPeriod: stats.today ? stats.today : ({})
    readonly property var allTimePeriod: stats.allTime ? stats.allTime : ({})
    readonly property bool english: stats.english === true
    readonly property bool tracking: ReaderViewModel.tracking
    readonly property string countLabel: english ? qsTr("Approximate Words Read")
                                                : qsTr("Characters Read")

    // The four history columns share the table width equally so the table
    // never runs past the panel inset; headers wrap between words instead.
    component HistoryCell: StyledLabel {
        Layout.fillWidth: true
        Layout.preferredWidth: 0
    }

    component HistoryValue: HistoryCell {
        horizontalAlignment: Text.AlignRight
        textStyle: Theme.calloutFont
        monospacedDigits: true
        maximumLineCount: 1
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: Math.round(Theme.calloutFont.pixelSize
                                     * Theme.statisticsHistoryMinimumScale)
    }

    function text(value) {
        return value ? value : "";
    }

    spacing: 0

    PanelHeader {
        Layout.fillWidth: true
        title: qsTr("Statistics")
        onCloseRequested: inspector.closeRequested()

        IconButton {
            icon: inspector.tracking ? "pause.fill" : "play.fill"
            diameter: Theme.closeButtonDiameter
            iconSize: Theme.closeButtonGlyph
            accessibleName: inspector.tracking ? qsTr("Pause Tracking")
                                               : qsTr("Start Tracking")
            onClicked: ReaderViewModel.toggleTracking()
        }
    }

    PanelScaffold {
        Layout.fillWidth: true
        Layout.fillHeight: true
        compact: true
        persistentScrollBar: true
        topPadding: 0
        horizontalPadding: Theme.panelHeaderPaddingHorizontal
        bottomPadding: Theme.panelHeaderPaddingHorizontal
        spacing: Theme.statisticsSectionSpacing

        HeroCard {
            objectName: "sessionHero"
            active: inspector.tracking

            Item {
                implicitHeight: Math.max(status.implicitHeight, sessionLabel.implicitHeight)

                Row {
                    id: status

                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Theme.statusDotSpacing

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: Theme.statusDotSize
                        height: Theme.statusDotSize
                        radius: Theme.statusDotRadius
                        color: inspector.tracking ? Theme.popupSuccess : Theme.textSecondary
                    }

                    StyledLabel {
                        text: inspector.tracking ? qsTr("Tracking") : qsTr("Paused")
                        textStyle: Theme.captionFont
                        weight: Theme.weightSemibold
                        secondary: !inspector.tracking
                    }
                }

                StyledLabel {
                    id: sessionLabel

                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Session")
                    textStyle: Theme.captionFont
                    secondary: true
                }
            }

            Column {
                StyledLabel {
                    width: parent.width
                    text: inspector.text(inspector.sessionPeriod.characters)
                    textStyle: Theme.heroCountFont
                    monospacedDigits: true
                    maximumLineCount: 1
                    fontSizeMode: Text.HorizontalFit
                    minimumPixelSize: Math.round(Theme.heroCountFont.pixelSize
                                                 * Theme.statisticsHeroMinimumScale)
                }

                StyledLabel {
                    width: parent.width
                    text: inspector.countLabel
                    textStyle: Theme.captionFont
                    secondary: true
                }
            }

            // Explicit widths keep either metric from collapsing.
            Row {
                id: metrics

                readonly property real half: (width - Theme.hairlineWidth - Theme.metricLeading) / 2

                MetricLabel {
                    width: metrics.half
                    value: inspector.text(inspector.sessionPeriod.speed)
                    label: qsTr("Reading Speed")
                }

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: Theme.hairlineWidth
                    height: Theme.metricDividerHeight
                    color: Theme.separator
                }

                Item {
                    width: Theme.metricLeading
                    height: Theme.hairlineWidth
                }

                MetricLabel {
                    width: metrics.half
                    value: inspector.text(inspector.sessionPeriod.duration)
                    label: qsTr("Reading Time")
                }
            }
        }

        Column {
            spacing: Theme.statisticsGroupSpacing

            Item {
                width: parent.width
                implicitHeight: Math.max(progressTitle.implicitHeight, percent.implicitHeight)

                SectionTitle {
                    id: progressTitle

                    anchors.left: parent.left
                    anchors.right: percent.left
                    anchors.rightMargin: Theme.spacingSm
                    text: qsTr("Book Progress")
                }

                StyledLabel {
                    id: percent

                    x: parent.width - width
                    text: inspector.text(inspector.stats.bookPercent)
                    textStyle: Theme.captionFont
                    weight: Theme.weightSemibold
                    monospacedDigits: true
                }
            }

            ProgressTrack {
                width: parent.width
                value: inspector.stats.bookFraction ? inspector.stats.bookFraction : 0
            }

            ValueRow {
                width: parent.width
                label: qsTr("Time to finish Book")
                value: inspector.text(inspector.stats.bookRemaining)
            }

            ValueRow {
                width: parent.width
                label: qsTr("Time to finish Chapter")
                value: inspector.text(inspector.stats.chapterRemaining)
            }
        }

        Column {
            spacing: Theme.statisticsHistorySpacing

            SectionTitle {
                width: parent.width
                text: qsTr("History")
            }

            GridLayout {
                width: parent.width
                columns: 4
                columnSpacing: Theme.tableColumnSpacing
                rowSpacing: Theme.tableRowSpacing

                Item {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 0
                }

                Repeater {
                    model: [inspector.countLabel, qsTr("Reading Speed"), qsTr("Reading Time")]

                    delegate: HistoryCell {
                        required property string modelData

                        Layout.alignment: Qt.AlignBottom
                        horizontalAlignment: Text.AlignRight
                        text: modelData
                        textStyle: Theme.caption2Font
                        secondary: true
                        wrapMode: Text.WordWrap
                    }
                }

                Rectangle {
                    Layout.columnSpan: 4
                    Layout.fillWidth: true
                    Layout.preferredHeight: Theme.hairlineWidth
                    color: Theme.separator
                }

                HistoryCell {
                    text: qsTr("Today")
                    textStyle: Theme.calloutFont
                    weight: Theme.weightMedium
                }
                HistoryValue { text: inspector.text(inspector.todayPeriod.characters) }
                HistoryValue { text: inspector.text(inspector.todayPeriod.speed) }
                HistoryValue { text: inspector.text(inspector.todayPeriod.duration) }
                HistoryCell {
                    text: qsTr("All Time")
                    textStyle: Theme.calloutFont
                    weight: Theme.weightMedium
                }
                HistoryValue { text: inspector.text(inspector.allTimePeriod.characters) }
                HistoryValue { text: inspector.text(inspector.allTimePeriod.speed) }
                HistoryValue { text: inspector.text(inspector.allTimePeriod.duration) }
            }
        }
    }
}
