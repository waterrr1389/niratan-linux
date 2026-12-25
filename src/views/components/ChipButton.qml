// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls
import Niratan

Button {
    id: chip

    property bool selected: false
    // On a glass plate the chip has no fill of its own.
    property bool onGlass: false
    // Off glass, an opaque capsule for a chip that floats over content.
    property bool floating: false
    // An SF Symbol name, drawn before the text unless requested otherwise.
    property string glyph
    property bool glyphAfterText: false

    implicitWidth: Math.max(implicitBackgroundWidth, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Theme.chipHeight
    leftPadding: Theme.chipPaddingHorizontal
    rightPadding: Theme.chipPaddingHorizontal
    topPadding: 0
    bottomPadding: 0
    opacity: enabled ? 1 : Theme.disabledOpacity
    font.pixelSize: Theme.captionFont.pixelSize
    font.weight: chip.selected ? Theme.fills(Ground.glass).chosenWeight : Theme.weightSemibold

    // The tint replaces the faint fill rather than covering it; the selected
    // accent fill takes no tint.
    background: Item {
        implicitHeight: Theme.chipHeight

        ContinuousRectangle {
            anchors.fill: parent
            visible: chip.floating && !chip.onGlass
            radius: height / 2
            color: Theme.solidFills.roundButton
            border.width: 1
            border.color: Theme.solidFills.roundButtonStroke
        }

        StateTint {
            id: chipTint

            button: chip
            active: !chip.selected
            radius: chip.onGlass || chip.floating ? height / 2 : Theme.chipRadius
            fillColor: chip.selected ? Theme.fills(Ground.glass).chosenChip
                     : chip.onGlass || chip.floating ? "transparent" : Theme.fills(Ground.glass).chip

            Behavior on fillColor {
                ColorAnimation {
                    duration: Theme.motionFast
                }
            }
        }

        ContinuousRectangle {
            anchors.fill: parent
            visible: chip.visualFocus
            radius: chipTint.radius
            color: "transparent"
            border.width: Theme.focusRingWidth
            // On the accent fill an accent ring would not show.
            border.color: chip.selected && !chip.Ground.glass
                          ? Theme.textPrimary : Theme.fills(chip.Ground.glass).focusRing
        }
    }

    contentItem: Item {
        implicitWidth: labelRow.implicitWidth
        implicitHeight: labelRow.implicitHeight

        Row {
            id: labelRow

            anchors.centerIn: parent
            spacing: Theme.chipGlyphSpacing
            layoutDirection: chip.glyphAfterText ? Qt.RightToLeft : Qt.LeftToRight

            Icon {
                anchors.verticalCenter: parent.verticalCenter
                visible: chip.glyph.length > 0
                name: chip.glyph
                size: Theme.chipGlyphSize
                color: label.color
            }

            Label {
                id: label

                anchors.verticalCenter: parent.verticalCenter
                text: chip.text
                font: chip.font
                color: chip.selected ? Theme.fills(Ground.glass).chosenChipLabel : Theme.textPrimary

                Behavior on color {
                    ColorAnimation {
                        duration: Theme.motionFast
                    }
                }
            }
        }
    }
}
