// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

AlertDialog {
    id: dialog

    // 0 deletes the selected session, 1 the selected day, 2 every recorded day.
    property int scope: 0
    // The selection the action refers to, supplied by the dashboard.
    property string sessionId
    property string dateKey

    function ask(value) {
        scope = value
        open()
    }

    title: scope === 0 ? qsTr("Delete This Session") : scope === 1
        ? qsTr("Delete This Day") : qsTr("Delete All Statistics")
    message: scope === 0 ? qsTr("Delete the selected reading session? This cannot be undone.")
        : scope === 1 ? qsTr("Delete the selected day's statistics? This cannot be undone.")
        : qsTr("Delete all statistics for this book? This cannot be undone.")
    acceptText: qsTr("Delete")
    rejectText: qsTr("Cancel")
    acceptDestructive: true
}
