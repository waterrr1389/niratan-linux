// SPDX-License-Identifier: GPL-3.0-or-later
//
// A capsule solid surface for the search field and menu pickers, following
// NativeMac/NativeGlassSurface.swift `nativeGlassCapsuleSurface()` and
// NativeGlassCapsuleSurfaceModifier. The radius is always half the height and
// follows height changes; the fill and hairline stroke are the card tint and
// the stroke token. PLAN.md keeps glass solid, so there is no blur or shadow.
//
// SwiftUI's `Capsule()` has continuous corners: the straight edges ease into
// the round ends without a visible seam. A Rectangle's half-circle ends meet
// the edges with a jump in curvature, which shows on a tall capsule, so the
// outline is drawn as a path instead. Each end is the curve
// x = L * sin(t)^(2/n), y = r * cos(t), where r is half the height and L the
// length the end takes along the edge, at most 2r. With n = 2L / r the tip
// keeps the radius r of a true capsule end, while for n > 2 the curvature
// rises from zero where the curve leaves the straight edge. A capsule too
// short for the eased ends falls back towards a plain ellipse (n = 2).
//
// The capsule clips rectangularly for the same reason as GlassSurface: a
// rounded clip needs a shader, which the software renderer used for review
// does not draw. Its content sits well inside the radius.

import QtQuick
import QtQuick.Shapes
import Niratan

Item {
    id: capsule

    readonly property real radius: height / 2
    readonly property int borderWidth: Theme.cardBorderWidth
    default property alias content: contentItem.data

    // The outline runs through the middle of the stroke, inset by half its
    // width so the stroke stays inside the item as a Rectangle border does.
    function outline(width: real, height: real, stroke: real): list<point> {
        const inset = stroke / 2
        const r = Math.max(0, (height - stroke) / 2)
        const span = Math.max(0, width - stroke)
        if (r <= 0 || span <= 0)
            return []
        const capLength = Math.min(2 * r, span / 2)
        const exponent = Math.max(2, 2 * capLength / r)
        const centerY = inset + r
        const leftX = inset + capLength
        const rightX = inset + span - capLength
        const steps = 48
        const points = []
        for (let i = 0; i <= steps; ++i) {
            const t = Math.PI * i / steps
            const reach = capLength * Math.pow(Math.abs(Math.sin(t)), 2 / exponent)
            points.push(Qt.point(rightX + reach, centerY - r * Math.cos(t)))
        }
        for (let i = 0; i <= steps; ++i) {
            const t = Math.PI + Math.PI * i / steps
            const reach = capLength * Math.pow(Math.abs(Math.sin(t)), 2 / exponent)
            points.push(Qt.point(leftX - reach, centerY - r * Math.cos(t)))
        }
        points.push(points[0])
        return points
    }

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            fillColor: Theme.cardBackground
            strokeColor: Theme.cardStroke
            strokeWidth: capsule.borderWidth
            joinStyle: ShapePath.RoundJoin

            PathPolyline {
                path: capsule.outline(capsule.width, capsule.height, capsule.borderWidth)
            }
        }
    }

    Item {
        id: contentItem

        anchors.fill: parent
        clip: true
    }
}
