// SPDX-License-Identifier: GPL-3.0-or-later
//
// Each segment is sized to its title, so the trend toolbar's groups pair up on a
// row at the normal window width.

import QtQuick
import Niratan

SegmentedPicker {
    property var labels: []

    model: labels
    minimumSegmentWidth: 0
}
