// SPDX-License-Identifier: GPL-3.0-or-later
//
// Find Subtitles Online for the open video. While it is open it takes every
// key and click of the player's window; closed, it takes none.

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

ModalSheet {
    id: panel

    // On the page of the site that has no key.
    signal settingsRequested(string section)
    // A subtitle was saved for the video shown last.
    signal installed(url subtitle)

    function showVideo(video: url, title: string, duration: real): void {
        panel.subtitle = title
        content.reset()
        finder.open(video, duration)
        panel.open()
    }

    // For another video: nothing found for this one may arrive while the panel
    // fades out.
    function stop(): void {
        finder.close()
        panel.close()
    }

    objectName: "subtitleSearchPanel"
    title: qsTr("Find Subtitles Online")

    onBackRequested: {
        if (finder.canCancel)
            finder.cancelSearch()
        else if (finder.pack.length > 0)
            finder.leavePack()
        else
            panel.close()
    }
    onClosed: finder.close()

    SubtitleSearchViewModel {
        id: finder

        objectName: "subtitleSearchModel"
        onInstalled: subtitle => {
            panel.installed(subtitle)
            if (finder.state !== "saved")
                panel.close()
        }
    }

    SubtitleSearchContent {
        id: content

        anchors.fill: parent
        search: finder
        onSettingsRequested: {
            const section = finder.settingsSection
            panel.close()
            panel.settingsRequested(section)
        }
        onCloseRequested: panel.close()
    }
}
