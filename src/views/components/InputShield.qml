// SPDX-License-Identifier: GPL-3.0-or-later
//
// Keeps pointer input on a surface drawn over other content, as
// docs/qml-input.md requires of a covering surface: clicks of every button,
// the wheel and hover that the surface's own controls do not take stop here
// instead of reaching the layers beneath. SwiftUI gives an opaque view this
// for free; Qt Quick lets input through unless an item takes it.
//
// Declare it as the first child of the covering surface, so the controls
// declared after it keep their own input. It fills its parent. The hover
// handler is attached to the parent itself: a blocking handler on a child
// would also hide hover from the parent's own handlers. Disabling the shield
// lets every kind of input through again.

import QtQuick

MouseArea {
    id: shield

    anchors.fill: parent
    acceptedButtons: Qt.AllButtons
    onWheel: event => event.accepted = true

    HoverHandler {
        parent: shield.parent
        enabled: shield.enabled
        blocking: true
    }
}
