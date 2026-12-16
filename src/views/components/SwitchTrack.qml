// SPDX-License-Identifier: GPL-3.0-or-later
//
// The track and knob of a switch, after the macOS switch: a capsule track, the
// accent when on, the focus ring as its border, and a white knob that slides
// to the control's visual position without animating while pressed. Shared by
// the style's Switch (src/views/style/Switch.qml) and the kit's ToggleSwitch;
// each sets the track's size and placement itself.
import QtQuick
import QtQuick.Templates as T
import Niratan

Rectangle {
    id: track

    required property T.Switch toggle

    radius: height / 2
    color: track.toggle.checked ? Theme.accent : Theme.trackBackground
    border.width: track.toggle.visualFocus ? Theme.focusRingWidth : 0
    border.color: Theme.accent

    Rectangle {
        readonly property real inset: Theme.switchKnobInset

        width: parent.height - 2 * inset
        height: width
        radius: width / 2
        y: inset
        x: Math.max(inset, Math.min(parent.width - width - inset,
                                    track.toggle.visualPosition * parent.width - width / 2))
        color: Theme.knob
        border.width: Theme.hairlineWidth
        border.color: Theme.controlStroke

        Behavior on x {
            enabled: !track.toggle.down
            NumberAnimation {
                duration: Theme.motionFast
                easing.type: Theme.easingState
            }
        }
    }
}
