// SPDX-License-Identifier: GPL-3.0-or-later
//
// Pointer input on the video canvas: the wheel sets the volume, a tap closes
// the speed panel or the Inspector or else toggles pause, and a double click toggles full screen.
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

    // Whether the latest tap landed on the Inspector, decided when the tap
    // happens: the single and double tap signals arrive a double-click
    // interval later, when the panel may have moved or closed.
    property bool tapOverInspector: false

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
        exclusiveSignals: TapHandler.SingleTap | TapHandler.DoubleTap
        onTapped: function (eventPoint) {
            input.tapOverInspector = input.overInspector(eventPoint.scenePosition)
        }
        onSingleTapped: {
            if (input.tapOverInspector)
                return
            if (input.speedPanelOpen)
                input.closeSpeedPanelRequested()
            else if (input.inspectorOpen)
                input.closeInspectorRequested()
            else
                input.pauseToggleRequested()
        }
        onDoubleTapped: {
            if (!input.tapOverInspector && !input.inspectorOpen && !input.speedPanelOpen)
                input.fullScreenToggleRequested()
        }
    }
}
