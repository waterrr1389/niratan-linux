// SPDX-License-Identifier: GPL-3.0-or-later
//
// What a page holding a VideoLibraryViewModel follows of the shell's Video
// window, after VideoPlayerScreen.observedContent: thumbnail generation pauses
// for a playback session's whole lifetime, including lookup and mining, and
// `videoClosed` is raised when the window closes its video, so the page can
// re-read the playback history. With no player window the library keeps
// generating.
import QtQuick
import Niratan

Item {
    id: watch

    required property VideoLibraryViewModel model
    property var playerWindow

    signal videoClosed()

    Binding {
        target: watch.model
        property: "thumbnailsSuspended"
        value: watch.playerWindow !== null && watch.playerWindow !== undefined
               && watch.playerWindow.videoSessionActive === true
    }

    Connections {
        target: watch.playerWindow ? watch.playerWindow : null
        ignoreUnknownSignals: true
        enabled: watch.playerWindow !== null && watch.playerWindow !== undefined

        function onVideoClosed() {
            watch.videoClosed()
        }
    }
}
