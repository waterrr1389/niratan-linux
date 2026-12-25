// SPDX-License-Identifier: GPL-3.0-or-later
//
// The fills kit controls draw themselves with, which depend on what they lie
// on. Theme holds two sets and Theme.fills() picks one; see Ground.

import QtQuick

QtObject {
    // A group of rows, on a page and in a compact panel.
    required property color card
    required property color cardStroke
    required property int cardRadius
    required property color compactCard
    required property color compactCardStroke
    required property int compactCardRadius
    // What a switch or a slider runs in.
    required property color track
    // What a segmented picker and a tab strip run in, and the capsule beneath the
    // picked one.
    required property color segmentTrack
    required property color tabTrack
    required property color selected
    // What is on or picked: a glyph, a segment's title, and a chip's fill and label.
    required property color chosen
    required property color chosenLabel
    required property color chosenChip
    required property color chosenChipLabel
    required property int chosenWeight
    // Buttons and pickers; the round button that closes a panel.
    required property color control
    required property color controlStroke
    required property color chip
    required property color roundButton
    required property color roundButtonStroke
    required property color field
    required property color inlineField
    required property color textSecondary
    // The outline of the control that has the keyboard.
    required property color focusRing
}
