// SPDX-License-Identifier: GPL-3.0-or-later
//
// The background of the controls that take typed text: `focused` turns its
// outline into the focus ring.
import QtQuick
import Niratan

ContinuousRectangle {
    id: field

    property bool focused: false

    radius: Theme.fieldRadius
    color: Theme.fills(Ground.glass).field
    border.width: field.focused ? Theme.focusRingWidth : Theme.hairlineWidth
    border.color: field.focused ? Theme.fills(Ground.glass).focusRing : Theme.fills(Ground.glass).controlStroke
}
