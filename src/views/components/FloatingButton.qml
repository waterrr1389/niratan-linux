// SPDX-License-Identifier: GPL-3.0-or-later
//
// An IconButton that floats over content on its own: over a `backdrop` its disc
// may be glass (see GlassPlate), else it is the solid button.

import QtQuick
import Niratan

IconButton {
    id: button

    property alias backdrop: plate.backdrop

    onGlass: plate.onGlass
    ink: plate.ink

    GlassPlate {
        id: plate

        z: -1
        anchors.fill: parent
        visible: plate.onGlass
        radius: height / 2
    }
}
