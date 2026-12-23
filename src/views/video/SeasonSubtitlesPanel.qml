// SPDX-License-Identifier: GPL-3.0-or-later
//
// Find Subtitles for the videos of a season, over the library page. A click
// beside the sheet and Escape leave a running download alone; the close button
// stops it, as its text says. What is saved by then stays.

import QtQuick
import Niratan

ModalSheet {
    id: panel

    signal settingsRequested()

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

    JimakuSeasonViewModel {
        id: subtitles

        objectName: "jimakuSeasonModel"
    }

    SeasonSubtitlesContent {
        id: content

        anchors.fill: parent
        season: subtitles
        onSettingsRequested: {
            panel.close()
            panel.settingsRequested()
        }
        onCloseRequested: panel.close()
    }
}
