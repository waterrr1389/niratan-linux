// SPDX-License-Identifier: GPL-3.0-or-later
//
// Find Subtitles for the videos of a season, over the library page. A click
// beside the sheet and Escape leave a running download alone; the close button
// stops it, as its text says. What is saved by then stays.

import QtQuick
import Niratan

ModalSheet {
    id: panel

    // On the page of the site that has no key.
    signal settingsRequested(string section)

    function showVideos(paths: list<string>, title: string): void {
        panel.subtitle = title
        content.reset()
        subtitles.open(paths)
        panel.open()
    }

    objectName: "seasonSubtitlesPanel"
    title: qsTr("Find Subtitles for a Season")

    onBackRequested: {
        if (subtitles.canCancel)
            subtitles.cancelSearch()
        else if (subtitles.state !== "running")
            panel.close()
    }
    onAboutToHide: subtitles.cancel()
    onClosed: subtitles.close()

    SubtitleSeasonViewModel {
        id: subtitles

        objectName: "subtitleSeasonModel"
    }

    SeasonSubtitlesContent {
        id: content

        anchors.fill: parent
        season: subtitles
        onSettingsRequested: {
            const section = subtitles.settingsSection
            panel.close()
            panel.settingsRequested(section)
        }
        onCloseRequested: panel.close()
    }
}
