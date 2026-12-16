// SPDX-License-Identifier: GPL-3.0-or-later
//
// The labels-hidden switch of a kit toggle row, drawn like the style's Switch
// (src/views/style/Switch.qml): a capsule track, the accent when on, a white
// knob that slides. `small` is SwiftUI's .controlSize(.small), which
// Features/Video/VideoInspectorView.swift toggleRow gives its switch: 28 by 16
// instead of 34 by 20. The control has no padding and no label, so the track
// is the whole control.
import QtQuick
import QtQuick.Templates as T
import Niratan

T.Switch {
    id: control

    // A click leaves the keyboard where it was, as on macOS (see the
    // style's Button.qml).
    focusPolicy: Qt.TabFocus

    property bool small: false

    implicitWidth: implicitIndicatorWidth
    implicitHeight: implicitIndicatorHeight
    padding: 0
    spacing: 0
    opacity: enabled ? 1 : Theme.disabledOpacity

    indicator: SwitchTrack {
        toggle: control
        implicitWidth: control.small ? Theme.smallSwitchWidth : Theme.switchWidth
        implicitHeight: control.small ? Theme.smallSwitchHeight : Theme.switchHeight
        width: control.width
        height: control.height
    }

    contentItem: Item {}
}
