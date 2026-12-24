// SPDX-License-Identifier: GPL-3.0-or-later
//
// Pointer input on the video canvas: the wheel sets the volume, a tap closes
// the speed panel or the Inspector or else toggles pause, and a double click
// toggles full screen.
//
// A tap acts at once instead of waiting whether a second one follows, so a
// double click takes back the pause its first click toggled. One whose first
// click closed a panel does nothing more.
//
// The handlers sit on `surface`, the stage itself: a handler makes its parent
// take every button, so on an item over the stage it would eat the
// subtitles' clicks.
// `volumeScroll` returns whether the wheel set the volume. A tap over the
// floating `inspector` belongs to the panel, not the canvas: on Wayland a tab
// click reached the stage through it and closed the panel.

import QtQuick

Item {
    id: input

    required property Item surface
    property Item inspector
    property bool inspectorOpen: false
    property bool speedPanelOpen: false
    // Taps act only while a video plays.
    property bool tapsEnabled: true
    // (x, y in surface coordinates, deltaX, deltaY, precise) -> bool
    property var volumeScroll: null

    signal closeSpeedPanelRequested()
    signal closeInspectorRequested()
    signal pauseToggleRequested()
    signal fullScreenToggleRequested()

    // Whether the latest first tap toggled pause.
    property bool tapToggledPause: false

    function overInspector(scenePosition) {
        if (!input.inspector || !input.inspector.visible)
            return false
        const local = input.inspector.mapFromItem(null, scenePosition.x, scenePosition.y)
        return local.x >= 0 && local.x <= input.inspector.width
            && local.y >= 0 && local.y <= input.inspector.height
    }

    WheelHandler {
        id: volumeWheel

        parent: input.surface
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: function (event) {
            const pixel = event.pixelDelta
            const precise = pixel.x !== 0 || pixel.y !== 0
            const deltaX = precise ? pixel.x : event.angleDelta.x
            const deltaY = precise ? pixel.y : event.angleDelta.y
            event.accepted = input.volumeScroll !== null
                && input.volumeScroll(volumeWheel.point.position.x, volumeWheel.point.position.y,
                                      deltaX, deltaY, precise)
        }
    }

    TapHandler {
        parent: input.surface
        enabled: input.tapsEnabled
        onSingleTapped: function (eventPoint) {
            input.tapToggledPause = false
            if (input.overInspector(eventPoint.scenePosition))
                return
            if (input.speedPanelOpen) {
                input.closeSpeedPanelRequested()
            } else if (input.inspectorOpen) {
                input.closeInspectorRequested()
            } else {
                input.tapToggledPause = true
                input.pauseToggleRequested()
            }
        }
        onDoubleTapped: {
            if (!input.tapToggledPause)
                return
            input.tapToggledPause = false
            input.pauseToggleRequested()
            input.fullScreenToggleRequested()
        }
    }
}
