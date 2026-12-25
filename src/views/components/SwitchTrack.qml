// SPDX-License-Identifier: GPL-3.0-or-later
//
// The track and knob of a switch, after the macOS switch: a capsule track, the
// accent when on, the focus ring around it, and a white knob at the control's
// visual position. Shared by the style's Switch
// (src/views/style/Switch.qml) and the kit's ToggleSwitch; each sets the
// track's size and placement itself.
//
// Motion: the knob travels on a Bouncy spring, overshooting its end by at
// most the inset; while the knob is dragged it follows the pointer one to
// one and springs from where it was left on release. While held it widens
// toward the track's centre, its outer edge fixed, on a Snappy spring both
// ways. The track colour crossfades; the focus ring switches at once.
import QtQuick
import QtQuick.Templates as T
import Niratan

ContinuousRectangle {
    id: track

    required property T.Switch toggle

    // The knob's position, 0 off to 1 on along its travel, owned by the
    // spring; it may overshoot either end.
    property real travel
    // 0 at rest, 1 while held: how far the knob has widened.
    property real stretch

    // The handler below is the only writer of `to`, so a drag's value and a
    // toggle's never race a binding. A switch starts at rest on its side.
    Spring on travel {
        id: travelSpring

        preset: Spring.Bouncy
    }

    Spring on stretch {
        to: track.toggle.down ? 1 : 0
        preset: Spring.Snappy
    }

    // A drag moves visualPosition while the control is down: the knob jumps
    // to stay centred under the pointer, as far as the track lets it. A click
    // or a key toggles after `down` is released, so its change of side
    // springs across.
    Connections {
        target: track.toggle

        function onVisualPositionChanged() {
            const position = track.toggle.visualPosition
            if (track.toggle.down) {
                travelSpring.to = Math.max(0, Math.min(1, (position * track.width - knob.diameter / 2
                                                           - knob.inset) / knob.span))
                travelSpring.snap()
            } else {
                travelSpring.to = position
            }
        }
    }

    Component.onCompleted: {
        travelSpring.to = track.toggle.visualPosition
        travelSpring.snap()
    }

    radius: height / 2
    color: track.toggle.checked ? Theme.accent : Theme.fills(Ground.glass).track

    Behavior on color {
        ColorAnimation {
            duration: Theme.motionFast
        }
    }

    // Clear of the track, whose accent would hide a ring of the same colour.
    ContinuousRectangle {
        anchors.fill: parent
        anchors.margins: -2 * Theme.focusRingWidth
        visible: track.toggle.visualFocus
        radius: height / 2
        color: "transparent"
        border.width: Theme.focusRingWidth
        border.color: Theme.fills(Ground.glass).focusRing
    }

    ContinuousRectangle {
        id: knob

        readonly property real inset: Theme.switchKnobInset
        readonly property real diameter: track.height - 2 * inset
        // How far the knob's left edge travels from off to on.
        readonly property real span: track.width - diameter - 2 * inset
        readonly property real extra: Theme.switchKnobStretch * diameter * track.stretch

        width: diameter + extra
        height: diameter
        radius: height / 2
        y: inset
        // The widening grows away from the side the knob rests on, so its
        // outer edge holds still. Overshoot past either end shows up to the
        // inset, clamped to the track's edge.
        x: Math.max(0, Math.min(track.width - width,
                                inset + track.travel * span
                                - extra * Math.max(0, Math.min(1, track.travel))))
        color: Theme.knob
        border.width: Theme.hairlineWidth
        border.color: Theme.controlStroke
    }
}
