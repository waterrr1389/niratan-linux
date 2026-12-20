// SPDX-License-Identifier: GPL-3.0-or-later
//
// The player's on-screen display, following
// Features/Video/VideoPlayerScreen+OSD.swift: inset from the top and leading
// edge of the video stage, a title with an optional value and a meter under
// them, fading out with the page's OSD timer. The panel behind it is the
// floating theme surface so the text stays readable over any frame; the text
// uses the kit's headline and callout roles and the meter is the kit's
// progress track.
pragma ComponentBehavior: Bound

import QtQuick
import Niratan

ContinuousRectangle {
    id: osd

    property string title
    property string value
    property real meter: -1
    // What the panel draws: the last content while shown, kept through the
    // fade-out after the page has cleared it.
    property string shownTitle
    property string shownValue
    property real shownMeter: -1

    anchors.topMargin: Theme.osdTopInset
    anchors.leftMargin: Theme.osdLeadingInset
    width: content.implicitWidth
    height: content.implicitHeight
    radius: Theme.osdRadius
    color: Theme.floatingBackground
    border.width: Theme.cardBorderWidth
    border.color: Theme.floatingStroke
    readonly property bool shown: osd.title.length > 0

    // 0 hidden, 1 shown: the fade, quicker out than in.
    property real reveal: 0
    Spring on reveal {
        to: osd.shown ? 1 : 0
        preset: osd.shown ? Spring.Smooth : Spring.Snappy
    }

    // Growth over the rest size: the entrance starts below it, a repeated
    // value bumps above it; the exit leaves it alone.
    property real pop: 0
    Spring on pop {
        id: popSpring

        to: 0
        preset: Spring.Bouncy
    }

    // Whether the last reaction already brought the OSD in, so a change while
    // it shows bumps instead of entering again.
    property bool live: false
    // The show began from fully hidden, so it enters rather than bumps.
    property bool entering: false

    opacity: Math.min(1, osd.reveal)
    visible: osd.shown || osd.reveal > 0
    scale: 1 + osd.pop
    // Pinned at the stage's top-left inset, so it grows away from that corner.
    transformOrigin: Item.TopLeft

    // A show arrives with its first title, and a step may change the title,
    // value and meter together; Qt.callLater folds them into one reaction.
    // Values bound at creation arrive as changes too; until the first
    // reaction after completion has passed, the OSD rests where it starts.
    property bool armed: false

    // Queued as a method rather than a closure: Qt drops a queued method
    // whose object is gone, so an OSD destroyed right after creation (a page
    // torn down at once) never runs it.
    Component.onCompleted: {
        osd.latch()
        Qt.callLater(osd.arm)
    }

    function arm() {
        osd.live = osd.shown
        osd.armed = true
    }

    // Reads the title itself: inside a change handler `shown` may not have
    // been re-evaluated yet.
    function latch() {
        if (osd.title.length === 0)
            return
        osd.shownTitle = osd.title
        osd.shownValue = osd.value
        osd.shownMeter = osd.meter
    }

    function react() {
        if (!osd.armed)
            return
        if (!osd.shown) {
            osd.live = false
            return
        }
        if (!osd.live && osd.entering)
            popSpring.reset(Theme.playerOsdEnterScale - 1)
        else
            osd.bump()
        osd.live = true
        osd.entering = false
    }

    // A swell for a repeated value. The velocity is topped up rather than
    // added to, by less the nearer the OSD already is to its widest swell, so
    // key repeat holds it a few percent up instead of piling bumps on bumps.
    function bump() {
        const wanted = Theme.playerOsdBumpVelocity
            * Math.max(0, Math.min(1, 1 - osd.pop / Theme.playerOsdBumpLimit))
        if (popSpring.velocity < wanted)
            popSpring.impulse(wanted - popSpring.velocity)
    }

    onShownChanged: {
        // The fade can settle a hair below zero; hidden is what visible says.
        if (osd.shown)
            osd.entering = osd.reveal <= 0
        Qt.callLater(osd.react)
    }
    onTitleChanged: {
        osd.latch()
        Qt.callLater(osd.react)
    }
    onValueChanged: {
        osd.latch()
        Qt.callLater(osd.react)
    }
    onMeterChanged: {
        osd.latch()
        Qt.callLater(osd.react)
    }

    Column {
        id: content

        padding: Theme.osdPadding
        spacing: Theme.osdSpacing

        Row {
            spacing: Theme.spacingSm

            StyledLabel {
                text: osd.shownTitle
                textStyle: Theme.headlineFont
            }

            StyledLabel {
                text: osd.shownValue
                textStyle: Theme.calloutFont
                secondary: true
                monospacedDigits: true
            }
        }

        ProgressTrack {
            id: meterBar

            visible: osd.shownMeter >= 0
            width: Theme.osdMeterWidth
            value: osd.shownMeter
        }
    }
}
