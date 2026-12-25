// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Templates as T
import Niratan

T.AbstractButton {
    id: control

    // A click leaves the keyboard where it was (see the style's Button.qml).
    focusPolicy: Qt.TabFocus

    property bool destructive: false
    // An SF Symbol name drawn before the text.
    property string glyph
    // The default action of a dialog: accent fill with on-accent text.
    property bool prominent: false
    // Every button sizes to its label; kept so existing callers still bind.
    property bool sizeToLabel: false
    // Caption semibold on a chip-high capsule.
    property bool small: false
    property bool busy: false

    implicitWidth: implicitContentWidth + leftPadding + rightPadding
    implicitHeight: Math.max(small ? Theme.chipHeight : Theme.capsuleHeight,
                             implicitContentHeight + topPadding + bottomPadding)
    leftPadding: small ? Theme.chipPaddingHorizontal : Theme.buttonPaddingHorizontal
    rightPadding: small ? Theme.chipPaddingHorizontal : Theme.buttonPaddingHorizontal
    opacity: enabled ? 1 : Theme.buttonDisabledOpacity
    scale: press.scale

    PressMotion {
        id: press

        pressed: control.down
        pressedScale: Theme.buttonPressedScale
    }

    contentItem: Item {
        // Measured from the label's own text, never from the row: the label's
        // width follows the button's, so measuring the row would feed the
        // button's width back into itself and collapse the label to nothing.
        implicitWidth: label.implicitWidth + control.leadingWidth
        implicitHeight: labelRow.implicitHeight

        Row {
            id: labelRow

            anchors.centerIn: parent
            spacing: Theme.chipGlyphSpacing

            BusyIndicator {
                anchors.verticalCenter: parent.verticalCenter
                width: Theme.chipGlyphSize
                height: width
                visible: control.busy
                running: visible
            }

            Icon {
                id: glyphIcon
                anchors.verticalCenter: parent.verticalCenter
                visible: control.glyph !== ""
                name: control.glyph
                size: control.small ? Theme.chipGlyphSize : Theme.glyphSize
                color: label.color
            }

            StyledLabel {
                id: label

                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(0, Math.min(implicitWidth, control.availableWidth
                                - control.leadingWidth))
                text: control.text
                textStyle: control.small ? Theme.captionFont : Theme.bodyFont
                weight: Theme.weightSemibold
                color: control.destructive ? Theme.popupDanger
                       : control.prominent ? Theme.textOnAccent : Theme.textPrimary
                elide: Text.ElideRight
            }
        }
    }

    readonly property real leadingWidth:
        (busy ? Theme.chipGlyphSize + Theme.chipGlyphSpacing : 0)
        + (glyph !== "" ? (small ? Theme.chipGlyphSize : Theme.glyphSize)
                          + Theme.chipGlyphSpacing : 0)

    background: ContinuousRectangle {
        radius: height / 2
        color: control.prominent ? Theme.accent : Theme.fills(Ground.glass).control
        border.width: control.visualFocus ? Theme.focusRingWidth : Theme.hairlineWidth
        // On the accent fill an accent ring would not show.
        border.color: !control.visualFocus ? Theme.fills(Ground.glass).controlStroke
                      : control.prominent ? Theme.textPrimary : Theme.fills(Ground.glass).focusRing

        StateTint {
            button: control
        }
    }
}
