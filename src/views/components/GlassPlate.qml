// SPDX-License-Identifier: GPL-3.0-or-later
//
// The surface of a control or panel that floats over content: glass, or the
// solid ContinuousRectangle of the same `radius`, `color` and `border`. This is
// the only place that chooses; the choice is InterfaceGlass's, and with glass off,
// without a `backdrop` or on a renderer without shaders the plate is solid.
//
//     GlassPlate {
//         anchors.fill: parent
//         backdrop: web              // what lies beneath
//         textHeavy: true            // a panel of text
//         radius: Theme.panelRadius
//         color: Theme.cardBackground
//     }
//
// Children lie on the plate. Three things are the owner's to do:
//
// - `backdrop` is what shows through and never contains the plate. An item
//   that is a texture itself (MpvItem, a GlassBackdrop) is read as it is; of
//   any other the plate captures the strip beneath itself, only while it shows.
//   Neighbouring plates share one GlassBackdrop.
// - A plate of controls turns dark or light with the picture, so what lies on
//   it is drawn in `ink`, its rings in `ringColor` and its tracks in
//   `trackColor`, and has no fill of its own (`onGlass`). Solid, these are the
//   theme's colours.
// - A `textHeavy` plate keeps the theme's side and stays near the tinted end
//   whatever the slider says. Its content needs no change: the kit's cards,
//   pickers and fields inside turn into flat tones on the glass (see Ground).
//
// Glass is for the few surfaces over rich content, not for content and not for
// glass on glass: see docs/liquid-glass.md.

import QtQuick
import Niratan

Item {
    id: plate

    property alias radius: solid.radius
    property alias color: solid.color
    property alias border: solid.border

    // The kit's cards, pickers and fields inside answer to this.
    Ground.glass: plate.onGlass && plate.textHeavy

    property Item backdrop: null
    property bool textHeavy: false
    // Whether the Drop style applies; it suits one bar, not every surface.
    property bool mayDrop: false
    // Whether the plate is only appearing, when it may turn without waiting.
    property bool appearing: false
    // The bar's motions, see LiquidGlass.
    property alias form: glass.form
    property alias press: glass.press
    property alias pressStrength: glass.pressStrength

    readonly property bool onGlass: InterfaceGlass.style > 0 && plate.backdrop !== null
                                    && glass.available

    // Whether the glass is dark, under light controls. It follows the picture
    // beneath, starting from the theme.
    property bool darkGlass: Theme.dark
    property color ink: !plate.onGlass || plate.textHeavy ? Theme.textPrimary
                      : plate.darkGlass ? Theme.glassLightInk : Theme.glassDarkInk
    readonly property color ringColor: plate.onGlass && !plate.textHeavy
                                       ? Qt.alpha(plate.ink, Theme.glassStrokeOpacity)
                                       : Theme.cardStroke
    readonly property color trackColor: plate.onGlass && !plate.textHeavy
                                        ? Qt.alpha(plate.ink, Theme.glassTrackOpacity)
                                        : Theme.trackBackground

    Behavior on ink {
        enabled: plate.onGlass

        ColorAnimation {
            duration: Theme.motionGlassInk
        }
    }

    // The picture has to be clearly on the other side of the theme before the
    // glass leaves it, and to stay there unless the change is a large one.
    readonly property real turningPoint: Theme.dark ? (plate.darkGlass ? 0.60 : 0.48)
                                                    : (plate.darkGlass ? 0.45 : 0.33)
    readonly property bool darkWanted: plate.textHeavy || glass.brightness < 0
        ? Theme.dark : glass.brightness < plate.turningPoint

    function weigh() {
        if (plate.darkWanted === plate.darkGlass)
            dwell.stop()
        else if (plate.appearing || plate.textHeavy)
            plate.darkGlass = plate.darkWanted
        else if (!dwell.running)
            dwell.start()
    }

    // Later, as a turn moves the turning point this depends on.
    onDarkWantedChanged: Qt.callLater(plate.weigh)

    Timer {
        id: dwell

        interval: Math.abs(glass.brightness - plate.turningPoint) > 0.12 ? 60 : 400
        onTriggered: plate.darkGlass = plate.darkWanted
    }

    ContinuousRectangle {
        id: solid

        anchors.fill: parent
        visible: !plate.onGlass
    }

    GlassBackdrop {
        id: strip

        anchors.fill: parent
        source: glass.visible && !glass.readsBackdrop ? plate.backdrop : null
        sourceRect: glass.backdropRect
        texel: plate.textHeavy ? 2 : 1
    }

    LiquidGlass {
        id: glass

        objectName: "liquidGlass"
        anchors.fill: parent
        visible: plate.onGlass
        backdrop: plate.backdrop
        capture: strip
        radius: plate.radius
        coarse: plate.textHeavy
        drop: plate.mayDrop && InterfaceGlass.style === 2
        tinting: plate.textHeavy ? Theme.glassTextTinting
                                   + (1 - Theme.glassTextTinting) * InterfaceGlass.tint
                                 : InterfaceGlass.tint
        dark: plate.darkGlass ? 1 : 0
        tint: plate.darkGlass ? Theme.glassDarkTint : Theme.glassLightTint
        onBrightnessChanged: plate.weigh()

        Behavior on dark {
            NumberAnimation {
                duration: Theme.motionGlassInk
            }
        }
    }
}
