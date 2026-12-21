// SPDX-License-Identifier: GPL-3.0-or-later
//
// The content area of a surface with rounded corners: a window, a side panel
// or a sheet. Content may scroll to the surface's bottom edge, with no strip
// left under it. A clip is rectangular, so the area ends just above the edge:
//
//     RoundedBody {
//         anchors.fill: parent
//         anchors.bottomMargin: clipInset
//         radius: surface.radius
//         contentInset: Theme.panelPaddingHorizontal
//     }
//
// The style's ScrollBar looks for the RoundedBody around it and ends its thumb
// where the corner begins.
import QtQuick
import Niratan

Item {
    id: body

    required property real radius
    // How far the content that scrolls keeps from the sides.
    property real contentInset: 0
    // Whether the area starts at the surface's top edge, below no header.
    property bool roundedTop: false

    // Clears the surface's stroke, the pixel a clip can grow by at a
    // fractional display scale, and the corner at the content's side.
    readonly property real clipInset: Math.ceil(2 * Theme.hairlineWidth
        + ContinuousCorners.depth(body.radius, body.contentInset))
}
