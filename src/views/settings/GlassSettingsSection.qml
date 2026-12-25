// SPDX-License-Identifier: GPL-3.0-or-later
//
// The glass of the floating controls, with a small live sample.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import Niratan

FormSection {
    id: section

    title: qsTr("Liquid Glass")
    footer: qsTr("For controls over videos and pages. Panels with much text stay tinted. "
                 + "Drop changes the playback bar only.")

    Item {
        width: parent ? parent.width : 0
        height: Theme.glassSampleHeight + 2 * Theme.rowPadding

        // The corners are masked rather than painted over, as the card may be
        // translucent itself. The glass reads the scene without the mask.
        Item {
            id: picture

            anchors.fill: parent
            anchors.margins: Theme.rowPadding
            layer.enabled: GraphicsInfo.api !== GraphicsInfo.Software
            layer.effect: MultiEffect {
                maskEnabled: true
                maskSource: outline
                maskThresholdMin: 0.5
                maskSpreadAtMin: 1.0
            }

            GlassSampleScene {
                id: scene

                anchors.fill: parent
            }
        }

        ContinuousRectangle {
            id: outline

            anchors.fill: picture
            // Concentric with the card.
            radius: Math.max(Theme.bookCoverRadius,
                             (section.surface as ContinuousRectangle).radius - Theme.rowPadding)
            visible: false
            layer.enabled: picture.layer.enabled
        }

        GlassPlate {
            id: sample

            anchors.centerIn: picture
            width: Math.min(picture.width - 2 * Theme.spacingLg, Theme.glassSampleWidth)
            height: Theme.glassSampleBarHeight
            backdrop: scene
            mayDrop: true
            radius: Theme.chromeFloatingRadius
            color: Theme.floatingBackground
            border.width: Theme.cardBorderWidth
            border.color: Theme.floatingStroke

            Row {
                anchors.centerIn: parent
                spacing: Theme.spacingLg

                Repeater {
                    model: ["backward.end.fill", "play.fill", "forward.end.fill", "camera"]

                    Icon {
                        required property string modelData

                        name: modelData
                        size: Theme.chromePlayGlyphSize
                        color: sample.ink
                    }
                }
            }
        }
    }

    FormDivider {}
    FormSegmentedRow {
        objectName: "liquidGlassStyleRow"
        fillsWidth: true
        model: [qsTr("Off"), qsTr("Glass"), qsTr("Drop")]
        currentIndex: InterfaceGlass.style
        onActivated: index => InterfaceGlass.style = index
    }

    FormDivider {}
    FormSliderRow {
        objectName: "liquidGlassTintRow"
        controlName: "liquidGlassSlider"
        enabled: InterfaceGlass.style > 0
        label: qsTr("More Clear")
        valueText: qsTr("More Tinted")
        value: InterfaceGlass.tint
        onMoved: value => InterfaceGlass.tint = value
    }
}
