// SPDX-License-Identifier: GPL-3.0-or-later
// Hoshi Reader 3faf24c Features/Settings/Anki/AnkiQueueView.swift body: the
// queued notes, each the word over its last error in red caption or else the
// added date (.dateTime.month().day().hour().minute()) in secondary caption;
// Send Now while the queue is not empty, disabled with a progress indicator
// while sending; "No Queued Cards" with a tray when empty; titled "Queued
// Cards". Swipe-to-delete becomes a visible Remove control and a context menu
// item, both disabled while sending, as desktop lists remove rows here.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Niratan

Item {
    id: page

    required property AnkiSettingsViewModel settings

    signal backRequested()

    objectName: "settings-ankiQueue"

    // Month, day, hour and minute in the locale's order: its short date
    // without the year, then its short time.
    function addedText(added: date): string {
        const locale = Qt.locale()
        const day = locale.dateFormat(Locale.ShortFormat)
            .replace(/^y+[^dM]*/, "").replace(/[^dM]*y+$/, "")
        return added.toLocaleString(locale, day + " " + locale.timeFormat(Locale.ShortFormat))
    }

    PageHeader {
        id: titleBand

        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        title: qsTr("Queued Cards")
        onBackRequested: page.backRequested()
    }

    PanelScaffold {
        id: form

        anchors.top: titleBand.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom

        FormSection {
            visible: page.settings.queuedCount > 0

            Repeater {
                model: page.settings.queuedNotes

                delegate: Column {
                    id: entry

                    required property var modelData
                    required property int index

                    objectName: "ankiQueuedRow"
                    width: parent ? parent.width : implicitWidth

                    FormDivider { visible: entry.index > 0 }

                    FormRow {
                        id: row

                        fillsRow: true

                        RowLayout {
                            width: row.width - Theme.fillRowPaddingHorizontal
                                   - Theme.fillRowPaddingHorizontal
                            spacing: Theme.rowSpacing

                            Column {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                Layout.preferredWidth: 0
                                spacing: Theme.rowSubtitleSpacing

                                StyledLabel {
                                    width: parent.width
                                    text: entry.modelData.word
                                    elide: Text.ElideRight
                                }

                                StyledLabel {
                                    objectName: "ankiQueuedError"
                                    visible: entry.modelData.lastError !== ""
                                    width: parent.width
                                    text: entry.modelData.lastError
                                    textStyle: Theme.captionFont
                                    color: Theme.popupDanger
                                    wrapMode: Text.Wrap
                                }

                                StyledLabel {
                                    objectName: "ankiQueuedDate"
                                    visible: entry.modelData.lastError === ""
                                    width: parent.width
                                    text: page.addedText(entry.modelData.added)
                                    textStyle: Theme.captionFont
                                    secondary: true
                                    elide: Text.ElideRight
                                }
                            }

                            GlyphButton {
                                objectName: "ankiQueuedRemove"
                                glyph: "trash"
                                filled: false
                                glyphColor: Theme.popupDanger
                                enabled: !page.settings.sending
                                Accessible.name: qsTr("Remove")
                                ToolTip.visible: hovered
                                ToolTip.text: qsTr("Remove")
                                onClicked: page.settings.removeQueued(entry.index)
                            }
                        }

                        TapHandler {
                            acceptedButtons: Qt.RightButton
                            gesturePolicy: TapHandler.ReleaseWithinBounds
                            onTapped: menu.popup()
                        }

                        Menu {
                            id: menu

                            popupType: Popup.Item

                            MenuItem {
                                objectName: "ankiQueuedRemoveAction"
                                text: qsTr("Remove")
                                enabled: !page.settings.sending
                                onTriggered: page.settings.removeQueued(entry.index)
                            }
                        }
                    }
                }
            }
        }

        FormSection {
            visible: page.settings.queuedCount > 0

            FormRow {
                objectName: "ankiQueueSendNow"
                label: qsTr("Send Now")
                clickable: true
                enabled: !page.settings.sending
                onTapped: page.settings.sendNow()

                BusyIndicator {
                    objectName: "ankiQueueSendBusy"
                    running: page.settings.sending
                    visible: running
                }
            }
        }
    }

    UnavailableView {
        objectName: "ankiQueueEmpty"
        visible: page.settings.queuedCount === 0
        anchors.centerIn: form
        width: form.column.width
        symbol: "tray"
        title: qsTr("No Queued Cards")
    }
}
