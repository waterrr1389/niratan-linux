// SPDX-License-Identifier: GPL-3.0-or-later
//
// An Icon whose glyph changes by a crossfade with a slight scale, for a
// control that toggles its symbol (play and pause, mute, full screen). It
// takes Icon's API: `name`, `size` and `color` in, `known`, `mirrored` and
// `source` out for the current `name`, and the same implicit size. `name` is
// what the caller set, at once; only the pixels move.
//
// Two glyphs share one 0..1 progress on a spring: the incoming one (the
// current `name`) fades and grows in from Theme.playerGlyphSwapScale while
// the outgoing one (the previous name) fades and shrinks toward it. Going
// back to the outgoing glyph mid-swap swaps the two roles and continues from
// where they are, so nothing jumps; a third name sends the incoming glyph
// out and starts again. At creation it rests on `name` with no swap.

import QtQuick
import Niratan

Item {
    id: crossfade

    property string name
    property real size: 16
    property color color: Theme.textPrimary
    property bool chosen: false

    readonly property bool known: crossfade.incoming.known
    readonly property bool mirrored: crossfade.incoming.mirrored
    readonly property url source: crossfade.incoming.source

    // Which slot holds the current name; the other holds the previous one.
    property bool firstIncoming: true
    readonly property Icon incoming: crossfade.firstIncoming ? first : second
    readonly property Icon outgoing: crossfade.firstIncoming ? second : first
    // 1 when the swap has ended: the incoming glyph alone, at full size.
    property real progress: 1
    property bool complete: false

    Spring on progress {
        id: swapSpring

        to: 1
        preset: Spring.Snappy
    }

    implicitWidth: crossfade.size
    implicitHeight: crossfade.size

    function swapTo(name) {
        if (!crossfade.complete) {
            crossfade.incoming.name = name
            return
        }
        if (crossfade.incoming.name === name)
            return
        const reversing = crossfade.progress < 1 && crossfade.outgoing.name === name
        const from = reversing ? 1 - crossfade.progress : 0
        crossfade.outgoing.name = name
        crossfade.firstIncoming = !crossfade.firstIncoming
        swapSpring.reset(from)
    }

    onNameChanged: crossfade.swapTo(crossfade.name)

    Component.onCompleted: {
        crossfade.incoming.name = crossfade.name
        crossfade.complete = true
    }

    component Slot: Icon {
        id: slot

        readonly property bool isIncoming: slot === crossfade.incoming
        readonly property real share: slot.isIncoming ? crossfade.progress : 1 - crossfade.progress

        anchors.fill: parent
        size: crossfade.size
        color: crossfade.color
        chosen: crossfade.chosen
        visible: slot.isIncoming || crossfade.progress < 1
        opacity: slot.share
        scale: Theme.playerGlyphSwapScale + (1 - Theme.playerGlyphSwapScale) * slot.share
    }

    Slot {
        id: first
    }

    Slot {
        id: second
    }
}
