// SPDX-License-Identifier: GPL-3.0-or-later
//
// The shared Home card surface. The page lays the card out; its implicitHeight
// is the content's. enter(order) plays the staggered entrance, held back
// `order` steps.
import QtQuick
import QtQuick.Layouts
import Niratan

HomePressable {
    id: card

    property string symbol
    property string caption
    property bool fillsHeight: false
    // The card's opaque colour, for covers and thumbnails whose corners are
    // covered in the surrounding colour.
    readonly property color surfaceColor: Qt.tint(Theme.windowBackground,
                                                  Theme.compactSectionBackground)
    default property alias cardContent: column.data
    // The page's layout: `columnBoxes`, each card's {row, x, width} by
    // object name, and `rowBoxes`, each row's {y, height}. A card without a
    // place is hidden.
    property var layout
    readonly property var columnBox: card.layout ? card.layout.columnBoxes[card.objectName] : undefined
    readonly property var rowBox: card.columnBox ? card.layout.rowBoxes[card.columnBox.row] : undefined
    readonly property bool entering: entrance.entering

    function enter(order: int) {
        entrance.play(order)
    }

    visible: !!card.columnBox
    x: card.columnBox ? card.columnBox.x : 0
    width: card.columnBox ? card.columnBox.width : 0
    y: card.rowBox ? card.rowBox.y : 0
    height: card.rowBox ? card.rowBox.height : 0
    implicitHeight: column.implicitHeight + 2 * Theme.dashboardCardPadding
    entranceOffset: entrance.offsetY
    entranceOpacity: entrance.progress

    GridEntrance {
        id: entrance

        rise: Theme.cardEntranceRise
    }

    ContinuousRectangle {
        width: card.width
        height: card.height
        radius: Theme.compactSectionRadius
        color: card.surfaceColor
    }

    ColumnLayout {
        id: column

        x: Theme.dashboardCardPadding
        y: Theme.dashboardCardPadding
        width: card.width - 2 * Theme.dashboardCardPadding
        height: card.fillsHeight ? card.height - 2 * Theme.dashboardCardPadding : implicitHeight
        spacing: Theme.dashboardCardContentSpacing

        HomeCaption {
            Layout.fillWidth: true
            visible: card.caption.length > 0
            symbol: card.symbol
            text: card.caption
        }
    }
}
