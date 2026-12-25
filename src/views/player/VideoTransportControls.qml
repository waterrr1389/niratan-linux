// SPDX-License-Identifier: GPL-3.0-or-later
//
// The previous/play/next group. Each button's `tip` is both its tooltip and
// its accessibility name.
pragma ComponentBehavior: Bound

import QtQuick
import Niratan

Row {
    id: transport

    objectName: "videoTransportControls"

    property bool isPlaying: false
    property bool previousEnabled: false
    property bool nextEnabled: false
    property bool onGlass: false
    property color ink: Theme.textPrimary

    signal togglePlaybackRequested()
    signal previousRequested()
    signal nextRequested()

    ChromeButton {
        onGlass: transport.onGlass
        ink: transport.ink
        objectName: "previousButton"
        anchors.verticalCenter: parent.verticalCenter
        tip: qsTr("Previous Episode")
        symbol: "backward.end.fill"
        enabled: transport.previousEnabled
        onClicked: transport.previousRequested()
    }

    ChromeButton {
        onGlass: transport.onGlass
        ink: transport.ink
        objectName: "playButton"
        tip: transport.isPlaying ? qsTr("Pause") : qsTr("Play")
        symbol: transport.isPlaying ? "pause.fill" : "play.fill"
        symbolSize: Theme.chromePlayGlyphSize
        diameter: Theme.chromePlayDiameter
        glyphName: "playIcon"
        bordered: true
        onClicked: transport.togglePlaybackRequested()
    }

    ChromeButton {
        onGlass: transport.onGlass
        ink: transport.ink
        objectName: "nextButton"
        anchors.verticalCenter: parent.verticalCenter
        tip: qsTr("Next Episode")
        symbol: "forward.end.fill"
        enabled: transport.nextEnabled
        onClicked: transport.nextRequested()
    }
}
