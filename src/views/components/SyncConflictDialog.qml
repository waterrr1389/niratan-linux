// SPDX-License-Identifier: GPL-3.0-or-later
//
// Asks which reading position to keep when this device and Drive both moved
// since they last agreed (SyncSettingsViewModel's pending conflict). The ttu
// prompt is an owner decision; Swift has none. Its layout and wording follow
// Features/Sync/Fushi/FushiConflictResolutionView.swift: a headline with a
// glyph and an explanation, one card for the book with both positions as
// "N% of the book" and "Updated <date>", the two answers on the card with the
// other device's prominent, and Decide Later trailing below. Swift's
// per-column glyphs (desktopcomputer, network) have no bundled icon and are
// left out.
//
// `active` opens and closes the sheet; the page binds it to the pending
// conflict. The three signals are the answers. Escape and Decide Later
// reject, which is "decide later"; a press outside does not close the sheet,
// so the question is never dismissed by accident, and being modal it keeps
// every click, hover and wheel from the page beneath (docs/qml-input.md).
// Closing because `active` turned false emits nothing.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import Niratan

Dialog {
    id: sheet

    objectName: "syncConflictDialog"

    property bool active: false
    property string bookTitle
    property real localProgress
    property real remoteProgress
    property date localDate
    property date remoteDate

    signal keepThisDevice()
    signal useOtherDevice()
    signal decideLater()

    function percentText(fraction) {
        const clamped = Math.min(Math.max(fraction, 0), 1)
        return qsTr("%1% of the book").arg(Number(clamped * 100).toLocaleString(Qt.locale(), "f", 1))
    }

    function dateText(date) {
        return qsTr("Updated %1").arg(Qt.locale().toString(date, Locale.ShortFormat))
    }

    onActiveChanged: sheet.active ? sheet.open() : sheet.close()
    Component.onCompleted: {
        if (sheet.active)
            sheet.open()
    }
    onRejected: sheet.decideLater()

    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    closePolicy: Popup.CloseOnEscape
    width: Math.min(Theme.conflictSheetWidth, parent ? parent.width - 2 * Theme.spacingLg
                                                     : Theme.conflictSheetWidth)
    padding: Theme.alertPadding
    topPadding: Theme.alertPadding
    bottomPadding: Theme.alertPadding
    focus: true

    background: Rectangle {
        radius: Theme.cardRadius
        color: Theme.cardBackground
        border.width: Theme.hairlineWidth
        border.color: Theme.cardStroke
    }

    header: null
    footer: null

    contentItem: Column {
        spacing: Theme.spacingLg

        Column {
            width: parent.width
            spacing: Theme.conflictHeaderSpacing

            Row {
                spacing: Theme.spacingSm

                Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    name: "arrow.triangle.2.circlepath"
                    size: Theme.title3Font.pixelSize
                }

                StyledLabel {
                    text: qsTr("Reading Progress Conflict")
                    textStyle: Theme.title3Font
                    weight: Theme.weightSemibold
                }
            }

            StyledLabel {
                width: parent.width
                text: qsTr("This device and the other device both moved since they last synced. Choose the position to keep; the other side is updated to match. Until you choose, neither side is changed.")
                textStyle: Theme.calloutFont
                secondary: true
                wrapMode: Text.Wrap
            }
        }

        Rectangle {
            width: parent.width
            implicitHeight: card.implicitHeight + 2 * Theme.insetCardPadding
            radius: Theme.insetCardRadius
            color: Theme.insetCardFill

            Column {
                id: card

                x: Theme.insetCardPadding
                y: Theme.insetCardPadding
                width: parent.width - 2 * Theme.insetCardPadding
                spacing: Theme.spacingMd

                StyledLabel {
                    width: parent.width
                    text: sheet.bookTitle
                    textStyle: Theme.headlineFont
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }

                Row {
                    width: parent.width
                    spacing: Theme.spacingMd

                    Repeater {
                        model: [
                            {
                                title: qsTr("This Device"),
                                percent: sheet.percentText(sheet.localProgress),
                                date: sheet.dateText(sheet.localDate),
                                name: "Local"
                            },
                            {
                                title: qsTr("Other Device"),
                                percent: sheet.percentText(sheet.remoteProgress),
                                date: sheet.dateText(sheet.remoteDate),
                                name: "Remote"
                            }
                        ]

                        delegate: Column {
                            id: column

                            required property var modelData

                            width: (card.width - Theme.spacingMd) / 2
                            spacing: Theme.spacingXs

                            StyledLabel {
                                width: parent.width
                                text: column.modelData.title
                                textStyle: Theme.subheadlineFont
                                weight: Theme.weightSemibold
                                elide: Text.ElideRight
                            }

                            StyledLabel {
                                objectName: "syncConflict" + column.modelData.name + "Percent"
                                width: parent.width
                                text: column.modelData.percent
                                textStyle: Theme.calloutFont
                                wrapMode: Text.Wrap
                            }

                            StyledLabel {
                                objectName: "syncConflict" + column.modelData.name + "Date"
                                width: parent.width
                                text: column.modelData.date
                                textStyle: Theme.captionFont
                                secondary: true
                                wrapMode: Text.Wrap
                            }
                        }
                    }
                }

                Flow {
                    width: parent.width
                    spacing: Theme.spacingSm

                    FormButton {
                        objectName: "syncConflictKeepButton"
                        text: qsTr("Keep This Device's Position")
                        onClicked: sheet.keepThisDevice()
                    }

                    FormButton {
                        objectName: "syncConflictUseOtherButton"
                        text: qsTr("Use Other Device's Position")
                        prominent: true
                        onClicked: sheet.useOtherDevice()
                    }
                }
            }
        }

        Item {
            width: parent.width
            implicitHeight: later.implicitHeight

            FormButton {
                id: later

                objectName: "syncConflictDecideLaterButton"
                anchors.right: parent.right
                text: qsTr("Decide Later")
                onClicked: sheet.reject()
            }
        }
    }
}
