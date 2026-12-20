// SPDX-License-Identifier: GPL-3.0-or-later
//
// Multi-line text area in the Niratan control style: the text field's fill and
// focus ring around wrapped text.
import QtQuick
import QtQuick.Controls.impl
import QtQuick.Templates as T
import Niratan

T.TextArea {
    id: control

    implicitWidth: Math.max(contentWidth + leftPadding + rightPadding,
                            implicitBackgroundWidth + leftInset + rightInset,
                            placeholder.implicitWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(contentHeight + topPadding + bottomPadding,
                             implicitBackgroundHeight + topInset + bottomInset,
                             placeholder.implicitHeight + topPadding + bottomPadding)

    padding: Theme.textAreaPadding
    leftPadding: Theme.fieldTextInset
    rightPadding: Theme.fieldTextInset

    color: Theme.textPrimary
    selectionColor: Theme.accent
    selectedTextColor: Theme.textOnAccent
    placeholderTextColor: Theme.textTertiary

    PlaceholderText {
        id: placeholder
        x: control.leftPadding
        y: control.topPadding
        width: control.width - (control.leftPadding + control.rightPadding)
        height: control.height - (control.topPadding + control.bottomPadding)
        text: control.placeholderText
        font: control.font
        color: control.placeholderTextColor
        verticalAlignment: control.verticalAlignment
        visible: !control.length && !control.preeditText
                 && (!control.activeFocus || control.horizontalAlignment !== Qt.AlignHCenter)
        elide: Text.ElideRight
        renderType: control.renderType
    }

    background: ContinuousRectangle {
        implicitWidth: Theme.textAreaMinimumWidth
        implicitHeight: Theme.textAreaMinimumHeight
        radius: Theme.fieldRadius
        color: Theme.fieldBackground
        border.width: control.activeFocus ? Theme.focusRingWidth : Theme.hairlineWidth
        border.color: control.activeFocus ? Theme.accent : Theme.controlStroke
    }
}
