// SPDX-License-Identifier: GPL-3.0-or-later
//
// Reuses the Settings appearance form. It saves for the active profile, and the
// open reader watches that file and reloads the chapter.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Niratan

ColumnLayout {
    id: panel

    required property SettingsViewModel settingsModel
    signal closeRequested()

    spacing: 0

    PanelHeader {
        Layout.fillWidth: true
        title: qsTr("Appearance")
        onCloseRequested: panel.closeRequested()
    }

    AppearanceSettings {
        settingsModel: panel.settingsModel
        Layout.fillWidth: true
        Layout.fillHeight: true
    }
}
