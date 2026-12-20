// SPDX-License-Identifier: GPL-3.0-or-later
//
// Without audio the panel opens on Resources; with audio and audiobook chapters
// it opens on Chapters. A user's choice sticks. The playback header stays mounted
// across tab switches, so they never touch playback. A colour pick rebuilds the
// reader document so cue colours change without reopening the book.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Niratan

Item {
    id: root

    objectName: "sasayakiInspector"

    required property SasayakiViewModel player
    property bool opened: false

    property int selectedTab: 0
    property bool userSelectedTab: false

    signal closeRequested()

    function selectDefaultTabIfNeeded() {
        if (userSelectedTab)
            return;
        selectedTab = (player.hasAudio && player.chapters.length > 0) ? 1 : 0;
    }

    function currentChapterTitle() {
        const id = player.currentAudiobookChapterId;
        if (id < 0)
            return "";
        const chapters = player.chapters;
        for (let index = 0; index < chapters.length; ++index) {
            if (chapters[index].id === id)
                return chapters[index].title;
        }
        return "";
    }

    onOpenedChanged: {
        if (!opened)
            return;
        sasayakiSettings.reload();
        playback.scrubTime = -1;
        // The search window starts from the model's default on every opening.
        root.player.matchSearchWindow = undefined;
        root.selectDefaultTabIfNeeded();
    }

    SasayakiSettingsViewModel {
        id: sasayakiSettings
    }

    Connections {
        target: root.player

        function onHasAudioChanged() {
            root.selectDefaultTabIfNeeded();
        }

        function onChaptersChanged() {
            root.selectDefaultTabIfNeeded();
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        PanelHeader {
            Layout.fillWidth: true
            title: qsTr("Sasayaki")
            subtitle: root.currentChapterTitle()
            onCloseRequested: root.closeRequested()
        }

        SasayakiPlaybackHeader {
            id: playback
            Layout.fillWidth: true
            Layout.leftMargin: Theme.readerInspectorFormInset
            Layout.rightMargin: Theme.readerInspectorFormInset
            Layout.bottomMargin: Theme.readerListBottomInset
            visible: root.player.hasAudio
            player: root.player
        }

        UnderlineTabBar {
            Layout.fillWidth: true
            Layout.bottomMargin: Theme.inspectorTabBarPaddingBottom
            tabs: [
                { text: qsTr("Resources"), icon: "tray.and.arrow.down" },
                { text: qsTr("Chapters"), icon: "list.bullet" },
                { text: qsTr("Settings"), icon: "gearshape" }
            ]
            currentIndex: root.selectedTab
            onTabActivated: index => {
                root.userSelectedTab = true;
                root.selectedTab = index;
            }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: root.selectedTab

            SasayakiResourcesTab {
                player: root.player
            }

            SasayakiChaptersTab {
                player: root.player
            }

            SasayakiSettingsTab {
                objectName: "sasayakiSettingsContent"
                player: root.player
                settings: sasayakiSettings
            }
        }
    }
}
