// SPDX-License-Identifier: GPL-3.0-or-later
//
// Accent link text that opens `url` externally, or, without a url, a bare
// action. The density follows the enclosing FormSection unless set.
import QtQuick
import QtQuick.Templates as T
import Niratan

T.AbstractButton {
    id: control

    // A click leaves the keyboard where it was (see the style's Button.qml).
    focusPolicy: Qt.TabFocus

    property url url
    // Caption semibold for a header action.
    property bool small: false
    property bool compact: section ? (section as FormSection).compact : false

    readonly property Item section: FormSections.enclosingSection(parent)

    implicitWidth: implicitContentWidth + leftPadding + rightPadding
    implicitHeight: implicitContentHeight + topPadding + bottomPadding
    padding: 0

    Accessible.role: Accessible.Link

    onClicked: {
        if (url.toString() !== "")
            Qt.openUrlExternally(url)
    }

    HoverHandler {
        cursorShape: Qt.PointingHandCursor
    }

    contentItem: StyledLabel {
        text: control.text
        textStyle: control.small ? Theme.captionFont : control.compact ? Theme.calloutFont : Theme.bodyFont
        weight: control.small ? Theme.weightSemibold : control.compact ? Theme.weightRegular : Theme.weightMedium
        color: control.enabled ? Theme.accent : Theme.textSecondary
        // A held link dims while pressed.
        opacity: control.down ? Theme.linkPressedOpacity : 1
        font.underline: control.hovered || control.visualFocus
        elide: Text.ElideRight
    }
}
