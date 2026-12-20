// SPDX-License-Identifier: GPL-3.0-or-later
//
// Children stack in a column and take the card's inner width.

import QtQuick
import Niratan

ContinuousRectangle {
    id: card

    property bool active: false
    default property alias content: body.data

    implicitHeight: body.implicitHeight + 2 * Theme.heroCardPadding
    radius: Theme.heroCardRadius
    color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b,
                   active ? Theme.heroCardActiveOpacity : Theme.heroCardIdleOpacity)

    Column {
        id: body

        x: Theme.heroCardPadding
        y: Theme.heroCardPadding
        width: card.width - 2 * Theme.heroCardPadding
        spacing: Theme.heroCardSpacing

        onChildrenChanged: {
            for (const child of children)
                child.width = Qt.binding(() => body.width)
        }
    }
}
