// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import Niratan

Column {
    id: metric

    property string value
    property string label

    spacing: Theme.metricSpacing

    StyledLabel {
        width: metric.width
        text: metric.value
        textStyle: Theme.headlineFont
        monospacedDigits: true
        maximumLineCount: 1
        // Shrinks to fit, so a number is never cut.
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: Math.round(Theme.headlineFont.pixelSize * Theme.metricMinimumScale)
    }

    StyledLabel {
        width: metric.width
        text: metric.label
        textStyle: Theme.caption2Font
        secondary: true
        elide: Text.ElideRight
    }
}
