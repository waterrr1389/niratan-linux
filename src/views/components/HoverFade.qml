// SPDX-License-Identifier: GPL-3.0-or-later
//
// Fades `target` in over motionHover while `shown` and out a little slower
// over motionFast, from wherever its opacity is, for hover tints and glyphs
// that appear under the pointer. The target starts hidden (opacity 0) or
// shown, as `shown` is when it is created; give it `visible: opacity > 0`.
import QtQuick
import Niratan

NumberAnimation {
    id: fade

    property bool shown: false

    property: "opacity"

    onShownChanged: {
        fade.stop()
        fade.duration = fade.shown ? Theme.motionHover : Theme.motionFast
        fade.to = fade.shown ? 1 : 0
        fade.start()
    }

    Component.onCompleted: {
        const item = fade.target as Item
        if (item)
            item.opacity = fade.shown ? 1 : 0
    }
}
