// SPDX-License-Identifier: GPL-3.0-or-later
//
// Text field in the Niratan control style, after the macOS text field: a
// rounded field fill with a hairline that turns into an accent ring on focus.
import QtQuick
import QtQuick.Controls.impl
import QtQuick.Templates as T
import Niratan

T.TextField {
    id: control

    implicitWidth: implicitBackgroundWidth + leftInset + rightInset
                   || Math.max(contentWidth, placeholder.implicitWidth) + leftPadding + rightPadding
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             contentHeight + topPadding + bottomPadding,
                             placeholder.implicitHeight + topPadding + bottomPadding)

    padding: Theme.textFieldPadding
    leftPadding: Theme.fieldTextInset
    rightPadding: Theme.fieldTextInset
    opacity: enabled ? 1 : Theme.disabledOpacity

    color: Theme.textPrimary
    selectionColor: Theme.accent
    selectedTextColor: Theme.textOnAccent
    placeholderTextColor: Theme.textTertiary
    verticalAlignment: TextInput.AlignVCenter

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
        implicitWidth: Theme.textFieldMinimumWidth
        implicitHeight: Theme.controlHeight
        radius: Theme.fieldRadius
        color: Theme.fieldBackground
        border.width: control.activeFocus ? Theme.focusRingWidth : Theme.hairlineWidth
        border.color: control.activeFocus ? Theme.accent : Theme.controlStroke
    }
}
