// SPDX-License-Identifier: GPL-3.0-or-later
//
// Motion tokens: durations, easing curves and the distances and scales things
// travel by. Views read every token through the Theme singleton.
//
// Springs (src/views/motion/spring_motion.h) are named by preset on the
// `Spring` itself; the tokens here say how far and how much, the preset how.

import QtQuick
import Niratan

QtObject {
    // Motion durations, in milliseconds. A view names a purpose, never a
    // curve or a number, so the same gesture moves the same way on every page.
    // Anything that can be interrupted or reversed while it runs (hover,
    // press, open and close, selection) takes a `Spring` preset instead
    // (src/views/motion/spring_motion.h); durations are for one-way fades,
    // timed dwell and loops. The motion factor (NIRATAN_MOTION_SCALE divided
    // by the Animation Speed setting) scales both together, live.
    readonly property real motionScale: ThemeState.motionScale
    readonly property int motionHover: Math.round(80 * motionScale)          // hover tint fades
    readonly property int motionPress: Math.round(90 * motionScale)          // press and release feedback
    readonly property int motionFast: Math.round(120 * motionScale)          // small state changes, chrome fades
    readonly property int motionNormal: Math.round(180 * motionScale)        // dialogs and other large surfaces
    readonly property int motionSlow: Math.round(220 * motionScale)          // panels, sidebars and page slides
    readonly property int motionScrollFade: Math.round(200 * motionScale)    // scroll thumb fade-out
    readonly property int motionScrollDwell: Math.round(600 * motionScale)   // how long the scroll thumb stays up
    readonly property int motionSpin: Math.round(1000 * motionScale)         // one spinner revolution
    readonly property int motionIndeterminate: Math.round(1200 * motionScale) // one indeterminate sweep
    // The gap between neighbours of a staggered entrance, and the most a
    // stagger may add up to, so a long list never waits on its last row.
    readonly property int motionStagger: Math.round(28 * motionScale)
    readonly property int motionStaggerLimit: Math.round(320 * motionScale)

    // Easing curves, as QtQuick's Easing enum. A Behavior uses one curve for
    // both directions, so easingStandard carries anything that moves or
    // appears; easingExit is only for an exit an explicit Transition selects.
    readonly property int easingStandard: Easing.OutCubic
    readonly property int easingExit: Easing.InCubic
    readonly property int easingState: Easing.InOutQuad
    readonly property int easingEmphasis: Easing.OutQuint
    readonly property int easingLoop: Easing.Linear
    // A popup or dialog grows from this scale while it fades in.
    readonly property real popupEnterScale: 0.96

    // Shell: the main window's sections, sidebar and selection indicators.
    // A new section's page rises this far as it fades in.
    readonly property real shellSectionRise: 8
    // The room a page's toolbar row leaves for the floating sidebar toggle
    // once the sidebar has collapsed; it grows with the collapse.
    readonly property real shellCollapsedToolbarInset: 44
    // A page pushed onto the bookshelf's stack slides over the one beneath,
    // which drifts this share of the distance and is dimmed by a Theme.shadow
    // scrim at this opacity (about 10% darker in light) while covered.
    readonly property real shellStackParallax: 1 / 3
    readonly property real shellStackDim: 0.6

    // Bookshelf: the book grid and its cards.
    // Shared by the book cards and the video posters: a hovered card lifts
    // this far, grows to this scale and shows this share of its drag shadow
    // (books only); a pressed one sinks to cardPressScale.
    readonly property real cardHoverLift: 2
    readonly property real cardHoverScale: 1.015
    readonly property real cardHoverShadow: 0.5
    readonly property real cardPressScale: 0.97
    // Cards entering after a shelf, list, mode or search change rise this far.
    readonly property real cardEntranceRise: 8

    // Reader and lookup: the lookup card, side panels and the mining toast.
    // The lookup card grows from lookupEnterScale at the looked-up word and
    // shrinks to lookupExitScale as it closes.
    readonly property real lookupEnterScale: 0.9
    readonly property real lookupExitScale: 0.97
    readonly property int videoLookupFadeIn: Math.round(110 * motionScale)
    readonly property int videoLookupFadeOut: Math.round(90 * motionScale)
    // The mining toast's success glyph pops from toastCheckPopScale.
    readonly property real toastCheckPopScale: 0.9
    // The reader's top info and bottom controls slide this far toward their
    // edge as they hide.
    readonly property real readerChromeSlide: 8
    // The gallery's thumbnails rise this far as they enter.
    readonly property real galleryEntranceRise: 8
    // A shown web view never fades below this. Qt Quick skips drawing an item
    // at zero opacity, and a results page that loads while it is not drawn
    // can come up without its bridge.
    readonly property real webViewLeastOpacity: 0.01

    // Player and statistics: the video chrome and the dashboard.
    // How far the playback bar sinks below its place while it hides.
    readonly property real playerChromeRise: 8
    // The OSD grows in from this scale. A repeated value change bumps it with
    // this velocity (scale units per second), a swell of about 3%, and key
    // repeat never swells it past the limit.
    readonly property real playerOsdEnterScale: 0.9
    readonly property real playerOsdBumpVelocity: 1
    readonly property real playerOsdBumpLimit: 0.03
    // The speed panel and the timeline preview rise this far toward their
    // place as they appear; the preview also grows from this scale.
    readonly property real playerPopoverRise: 4
    readonly property real playerPreviewEnterScale: 0.94
    // A toggled chrome glyph swaps through this scale: on a 14-20 px glyph a
    // smaller change reads as a plain crossfade.
    readonly property real playerGlyphSwapScale: 0.8

    // Controls: switches, segmented pickers, tab bars, buttons and popups.
    // A hover or press tint fades out a little slower than it fades in
    // (motionHover), so a passing pointer leaves no flicker.
    readonly property int motionTintOut: Math.round(130 * motionScale)
    // An icon-only button shrinks to this while held; a capsule button to
    // buttonPressedScale.
    readonly property real iconPressedScale: 0.92
    // A held switch knob widens toward the track's centre by this share of
    // its diameter.
    readonly property real switchKnobStretch: 0.3
    // A dialog pops in from this scale, just past full size on easingPop
    // (OutBack at its default overshoot peaks under 1.01 from here).
    readonly property real dialogEnterScale: 0.92
    readonly property int easingPop: Easing.OutBack
    // A badge or checkmark pops in from this scale, past full size on a
    // Bouncy spring.
    readonly property real popEnterScale: 0.9

    // Window chrome: the frameless windows' open motion.
    // A shown window's content rises this far into place as it fades in.
    readonly property real chromeOpenRise: 6
}
