// SPDX-License-Identifier: GPL-3.0-or-later
//
// Switch in the Niratan control style, after the macOS switch: a capsule track,
// the accent when on, with a white knob that slides.
import QtQuick
import QtQuick.Templates as T
import Niratan

T.Switch {
    id: control

    // A click leaves the keyboard where it was, as on macOS (see Button.qml).
    focusPolicy: Qt.TabFocus

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding,
                             implicitIndicatorHeight + topPadding + bottomPadding)

    padding: Theme.switchPadding
    spacing: Theme.switchSpacing
    opacity: enabled ? 1 : Theme.disabledOpacity

    indicator: SwitchTrack {
        toggle: control
        implicitWidth: Theme.switchWidth
        implicitHeight: Theme.switchHeight
        x: control.text ? (control.mirrored ? control.width - width - control.rightPadding
                                            : control.leftPadding)
                        : control.leftPadding + (control.availableWidth - width) / 2
        y: control.topPadding + (control.availableHeight - height) / 2
    }

    contentItem: Text {
        leftPadding: control.indicator && !control.mirrored ? control.indicator.width + control.spacing : 0
        rightPadding: control.indicator && control.mirrored ? control.indicator.width + control.spacing : 0
        text: control.text
        font: control.font
        color: Theme.textPrimary
        elide: Text.ElideRight
        verticalAlignment: Text.AlignVCenter
    }
}
