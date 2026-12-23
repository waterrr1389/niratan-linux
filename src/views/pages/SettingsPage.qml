// SPDX-License-Identifier: GPL-3.0-or-later
//
// The main window keeps this page and its Appearance form alive after the first
// visit, so entering Settings again is immediate. enter() selects Appearance,
// scrolled to the top with the source list focused; enter(section) selects that
// rail entry instead. leave() closes any menu, popup or dialog the page opened
// so nothing stays up behind another section. The other forms are created when
// selected and destroyed on deselection or when Settings is left.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Niratan

RowLayout {
    id: page

    property real toolbarInset: 0
    readonly property real columnWidth: Math.min(240, Math.max(180, width * 0.28))

    // Every section except Appearance; null while Appearance is selected.
    readonly property Component otherForm: {
        switch (sidebar.selected) {
        case 0: return profiles
        case 2: return dictionaries
        case 3: return anki
        case 4: return jiten
        case 5: return statistics
        case 6: return sasayaki
        case 7: return wordAudio
        case 8: return videoSettings
        case 9: return jimaku
        case 10: return subdl
        case 11: return syncSettings
        default: return null
        }
    }

    // False between leave() and enter(), while another section shows.
    property bool shown: true

    // Forwarded by the Video form so MainWindow can reload an open player.
    signal videoSettingsChanged()

    objectName: "settingsPage"
    spacing: 0

    // The kept Appearance form re-reads the active profile whenever it
    // appears again, as a profile switch may have happened meanwhile.
    onOtherFormChanged: {
        if (page.shown && page.otherForm === null)
            appearanceForm.settingsModel.reload()
    }

    Component.onCompleted: sidebar.forceActiveFocus()

    // The rail entries a caller may open Settings on (SettingsSectionRail's
    // sections).
    readonly property int appearanceSection: 1
    readonly property int jitenSection: 4
    readonly property int statisticsSection: 5
    readonly property int jimakuSection: 9
    readonly property int subdlSection: 10

    // Opens on `section` when given, else on Appearance.
    function enter(section) {
        page.shown = true
        sidebar.selected = section ?? page.appearanceSection
        appearanceForm.settingsModel.reload()
        const flick = appearanceForm.flickable
        flick.contentY = flick.originY
        sidebar.forceActiveFocus()
    }

    // Selecting Appearance also ends the lifetime of any other open form, as
    // leaving Settings did when the whole page was destroyed.
    function leave() {
        page.shown = false
        page.closeTransient(page)
        sidebar.selected = 1
    }

    // Closes open popups, menus and dialogs among the page's objects.
    function closeTransient(object) {
        const owned = object.data ?? object.contentData ?? []
        for (let index = 0; index < owned.length; ++index) {
            const child = owned[index]
            if (!child)
                continue
            if (typeof child.close === "function" && child.visible === true)
                child.close()
            page.closeTransient(child)
        }
    }

    SettingsSectionRail {
        id: sidebar

        Layout.minimumWidth: page.columnWidth
        Layout.preferredWidth: page.columnWidth
        Layout.maximumWidth: page.columnWidth
        Layout.fillHeight: true
        toolbarInset: page.toolbarInset
    }

    ColumnLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 0

        // Match the leading column's toolbar; the form clips below it.
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: sidebar.toolbarHeight
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            AppearanceSettings {
                id: appearanceForm

                anchors.fill: parent
                visible: page.otherForm === null
            }

            Loader {
                anchors.fill: parent
                active: page.otherForm !== null
                sourceComponent: page.otherForm
            }
        }
    }

    Component { id: profiles; ProfilesPage {} }
    Component { id: dictionaries; DictionarySettingsPage {} }
    Component { id: anki; AnkiSettingsPage {} }
    Component { id: jiten; JitenSettings {} }
    Component { id: statistics; StatisticsSettings {} }
    Component { id: sasayaki; SasayakiSettingsForm {} }
    Component { id: wordAudio; WordAudioSettings {} }
    Component {
        id: videoSettings

        VideoSettings {
            onVideoSettingsChanged: page.videoSettingsChanged()
        }
    }
    Component { id: jimaku; JimakuSettings {} }
    Component { id: subdl; SubdlSettings {} }
    Component { id: syncSettings; SyncSettings {} }
}
