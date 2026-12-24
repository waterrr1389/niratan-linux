// SPDX-License-Identifier: GPL-3.0-or-later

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

    ClickGuard {
        id: once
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
                                onClicked: once.run(() => page.settings.removeQueued(entry.index))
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
                enabled: !page.settings.sending && !page.settings.busy
                onTapped: page.settings.sendNow()

                BusyIndicator {
                    objectName: "ankiQueueSendBusy"
                    running: page.settings.sending || page.settings.busy
                    visible: running
                }
            }

            FormError {
                x: Theme.rowPadding
                width: parent.width - 2 * x
                bottomPadding: Theme.rowWrappedPadding
                text: page.settings.connectionError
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

    PageNotice {
        count: page.settings.removedQueuedCount
        describe: count => count === 1 ? qsTr("Card Removed") : qsTr("%1 Cards Removed").arg(count)
        onUndoRequested: page.settings.undoRemoveQueued()
        onExpired: page.settings.finishRemoveQueued()
    }
}
