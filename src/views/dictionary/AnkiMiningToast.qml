// SPDX-License-Identifier: GPL-3.0-or-later
//
// Features/Popup/PopupView.swift (topToast, showMiningToast and
// AnkiMiningToastView): status tint, sizing, and move plus fade, on a themed
// floating surface with desktop icons.
//
// Motion: the toast drops in from
// above the window edge on Spring.Bouncy and leaves upward on Spring.Snappy;
// a new mine while it leaves turns it around where it is. A status change
// while shown keeps it in place: the tint crossfades and, for "added", the
// status glyph pops.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.impl
import QtQuick.Layouts
import Niratan

Item {
    id: toast

    required property string status
    required property string message
    property real topInset: 0

    // Retain the last content while the dismissed toast moves offscreen.
    property string displayedStatus: ""
    property string displayedMessage: ""
    onStatusChanged: {
        if (status.length) {
            displayedStatus = status
            displayedMessage = message
        }
    }
    // Only success pops its glyph, with the entrance or while shown.
    onDisplayedStatusChanged: {
        if (displayedStatus === "added")
            glyphSpring.reset(Theme.toastCheckPopScale)
    }
    onMessageChanged: {
        if (status.length)
            displayedMessage = message
    }

    readonly property color tint: {
        switch (displayedStatus) {
        case "added": return Theme.popupSuccess
        case "duplicate": return Theme.popupWarning
        case "failed": return Theme.popupDanger
        default: return Theme.popupInfo
        }
    }
    // The tint a status change crossfades to; a hidden toast takes its next
    // tint at once.
    property color shownTint: tint
    Behavior on shownTint {
        enabled: reveal.progress > 0
        ColorAnimation {
            duration: Theme.motionFast
        }
    }
    // The status glyph's scale, owned by its spring.
    property real glyphScale
    Spring on glyphScale {
        id: glyphSpring
        to: 1
        preset: Spring.Bouncy
    }
    readonly property string title: {
        switch (displayedStatus) {
        case "added": return qsTr("Card Added")
        case "duplicate": return qsTr("Duplicate Found")
        case "failed": return qsTr("Add Failed")
        default: return qsTr("Sent to Anki")
        }
    }
    readonly property string iconName: {
        switch (displayedStatus) {
        case "added": return "emblem-default"
        case "duplicate": return "edit-copy"
        case "failed": return "dialog-warning"
        default: return "mail-send"
        }
    }
    readonly property string fallbackIcon: {
        switch (displayedStatus) {
        case "added": return "\u2713"
        case "duplicate": return "\u29c9"
        case "failed": return "\u26a0\ufe0e"
        default: return "\u27a4"
        }
    }
    anchors.top: parent.top
    anchors.horizontalCenter: parent.horizontalCenter
    anchors.topMargin: Math.max(Theme.toastInset, topInset + Theme.toastInset)
    width: Math.max(0, Math.min(Theme.toastMaximumWidth, parent.width - 2 * Theme.toastInset))
    height: content.implicitHeight + 2 * Theme.toastPaddingVertical
    z: 1000
    enabled: false
    visible: status.length > 0 || reveal.progress > 0
    opacity: Math.min(1, reveal.progress)
    transform: RevealTranslate {
        id: reveal

        shown: toast.status.length > 0
        distance: -(toast.height + toast.anchors.topMargin)
        enterPreset: Spring.Bouncy
        exitPreset: Spring.Snappy
    }

    ContinuousRectangle {
        anchors.fill: parent
        radius: Theme.toastRadius
        color: Qt.tint(Theme.floatingBackground, Qt.alpha(toast.shownTint, 0.16))
        border.width: Theme.cardBorderWidth
        border.color: Qt.alpha(toast.shownTint, 0.32)
    }

    RowLayout {
        id: content
        anchors.fill: parent
        anchors.leftMargin: Theme.toastInset
        anchors.rightMargin: Theme.toastPaddingTrailing
        anchors.topMargin: Theme.toastPaddingVertical
        anchors.bottomMargin: Theme.toastPaddingVertical
        spacing: Theme.toastSpacing

        Rectangle {
            Layout.preferredWidth: Theme.toastBadgeDiameter
            Layout.preferredHeight: Theme.toastBadgeDiameter
            radius: width / 2
            color: Qt.alpha(toast.shownTint, 0.16)

            // The glyph and its fallback pop together; the circle stays.
            Item {
                anchors.fill: parent
                scale: toast.glyphScale

                IconImage {
                    id: icon
                    anchors.centerIn: parent
                    width: Theme.toastGlyph
                    height: Theme.toastGlyph
                    sourceSize.width: Theme.toastGlyph
                    sourceSize.height: Theme.toastGlyph
                    name: toast.iconName
                    color: toast.shownTint
                }
                StyledLabel {
                    anchors.centerIn: parent
                    visible: icon.status !== Image.Ready
                    text: toast.fallbackIcon
                    color: toast.shownTint
                    textStyle: Theme.toastGlyphFont
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.toastLineSpacing

            StyledLabel {
                Layout.fillWidth: true
                text: toast.title
                textFormat: Text.PlainText
                textStyle: Theme.headlineFont
                elide: Text.ElideRight
            }
            StyledLabel {
                Layout.fillWidth: true
                text: toast.displayedMessage
                textFormat: Text.PlainText
                textStyle: Theme.calloutFont
                secondary: true
                maximumLineCount: 2
                wrapMode: Text.Wrap
                elide: Text.ElideRight
            }
        }
    }
}
