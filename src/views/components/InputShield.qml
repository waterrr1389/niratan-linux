// SPDX-License-Identifier: GPL-3.0-or-later
//
// Keeps pointer input on a surface drawn over other content, as
// docs/qml-input.md requires of a covering surface: clicks of every button,
// the wheel and hover that the surface's own controls do not take stop here
// instead of reaching the layers beneath; Qt Quick lets input through unless
// an item takes it.
//
// Declare it as the first child of the covering surface, so the controls
// declared after it keep their own input. It fills its parent. It takes
// hover as an item, not through a blocking HoverHandler: a hovered item ends
// the search for items beneath it, while the surface's own HoverHandlers
// still report. A blocking handler would silence those too, wherever it is
// attached. Disabling the shield lets every kind of input through again.
//
// Where it covers the window's title strip, a drag on it still moves the window
// (WindowDragArea).

import QtQuick
import Niratan

WindowDragArea {
    id: shield

    anchors.fill: parent
    acceptedButtons: Qt.AllButtons
    hoverEnabled: true
    onWheel: event => event.accepted = true
}
