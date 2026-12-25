// SPDX-License-Identifier: GPL-3.0-or-later
//
// The window buttons of a frameless ChromeWindow: minimise, maximise/restore
// and close, leading to trailing, where KDE puts them, as small thin glyphs
// (Phosphor light: a minus, a square or two stacked squares while maximised,
// a cross) that firm up while the pointer is over the title bar row.
//
// The row finds its window itself and exists only while that window draws
// its own title bar and is not full screen. Within that, the window says
// whether the buttons show (`shown`) and how far they travel as they come and
// go (`distance`), on the RevealTranslate the window's other chrome moves
// with. Hidden buttons take no input at once. A row created showing starts
// at rest, as do buttons coming back from full screen. `framed` sets the row
// on a glass capsule padded as a ToolbarGroup, so the glyphs read over the
// chapter or the video; over a `backdrop` the capsule may be glass.
// `hoverHeight` is the height of the title bar row
// from the window's top: a passive hover over that band, the full width,
// takes no input from what lies there. Close calls the window's close(), so
// its onClosing runs as for any close.
//
// While the window is maximised the buttons reach the screen's top edge, and
// close its trailing edge too, as title bar buttons do: a press in the gap
// above a button, or beside close, is that button's, so a pointer thrown into
// the corner closes the window.

import QtQuick
import Niratan

Item {
    id: group

    property bool shown: true
    property bool framed: false
    property Item backdrop: null
    // Keeps the theme's side, beside toolbar groups that do or over a backdrop
    // that is mostly text; see GlassPlate.
    property alias textHeavy: plate.textHeavy
    property real hoverHeight: 0
    property real distance: 0

    readonly property ChromeWindow chrome: Window.window as ChromeWindow
    readonly property bool available: group.chrome !== null && group.chrome.titleBarShown
    readonly property bool showing: group.available && group.shown
    readonly property bool maximized: group.chrome !== null
                                      && group.chrome.visibility === Window.Maximized
    readonly property bool rowHovered: rowHover.hovered
                                       && rowHover.point.position.y < group.hoverHeight
    // The pointer over the buttons, their capsule or their reach to the
    // screen edges, which a window whose chrome hides on its own (the
    // video's) reads to keep it shown.
    readonly property bool buttonsHovered: group.available
                                           && (buttonsHover.hovered || edgeReach.containsMouse)

    // The gaps between the row and the window's top and trailing edges, which
    // the buttons take over while maximised.
    readonly property real topReach: group.maximized ? group.y + row.y : 0
    readonly property real trailingReach: group.maximized && group.parent
                                          ? group.parent.width - group.x - row.x - row.width : 0

    // A framed row is padded as ToolbarGroup pads its row.
    implicitWidth: row.implicitWidth + (group.framed ? 8 : 0)
    implicitHeight: group.framed ? Theme.toolbarItemHeight : row.implicitHeight

    visible: group.available && (group.shown || reveal.progress > 0)
    enabled: group.showing
    opacity: Math.min(1, reveal.progress)
    transform: RevealTranslate {
        id: reveal

        shown: group.showing
        distance: group.distance
    }

    // Buttons that become available (the window found, full screen left)
    // are there at once; only `shown` fades them.
    onAvailableChanged: {
        if (group.showing)
            reveal.snap()
    }
    Component.onCompleted: {
        if (group.showing)
            reveal.snap()
    }

    // The pointer over the title bar row, `hoverHeight` deep across the
    // window. The handler watches the whole window from the buttons' parent
    // rather than from an item laid over the row, which would take the hover
    // from the buttons and the toolbar controls beneath it.
    HoverHandler {
        id: rowHover

        parent: group.parent
        enabled: group.showing
    }

    // Passive, on the buttons' ancestor, so the buttons keep their hover;
    // the group's area takes the capsule's padding too.
    HoverHandler {
        id: buttonsHover

        enabled: group.showing
    }

    GlassPlate {
        id: plate

        anchors.fill: parent
        visible: group.framed
        backdrop: group.framed ? group.backdrop : null
        appearing: reveal.progress < 1
        radius: height / 2
        color: Theme.cardBackground
        border.width: Theme.cardBorderWidth
        border.color: Theme.cardStroke
    }

    // The capsule around and between the buttons is title bar, not a gap to click
    // through onto what lies beneath.
    TitleBarArea {
        z: -2
        visible: group.framed
        anchors.fill: parent
    }

    Row {
        id: row

        anchors.centerIn: parent
        spacing: Theme.windowButtonSpacing

        WindowButton {
            id: minimizeButton

            objectName: "windowMinimizeButton"
            symbol: "window.minimize"
            rowHovered: group.rowHovered
            onGlass: plate.onGlass
            ink: plate.ink
            text: qsTr("Minimize")
            edgeHovered: edgeReach.hoveredButton === minimizeButton
            onClicked: group.chrome.showMinimized()
        }

        WindowButton {
            id: maximizeButton

            objectName: "windowMaximizeButton"
            symbol: group.maximized ? "window.restore" : "window.maximize"
            rowHovered: group.rowHovered
            onGlass: plate.onGlass
            ink: plate.ink
            text: group.maximized ? qsTr("Restore") : qsTr("Maximize")
            edgeHovered: edgeReach.hoveredButton === maximizeButton
            onClicked: group.chrome.toggleMaximized()
        }

        WindowButton {
            id: closeButton

            objectName: "windowCloseButton"
            symbol: "window.close"
            danger: true
            rowHovered: group.rowHovered
            onGlass: plate.onGlass
            ink: plate.ink
            text: qsTr("Close")
            edgeHovered: edgeReach.hoveredButton === closeButton
            onClicked: group.chrome.close()
        }
    }

    // The buttons' reach to the screen edges while maximised: the band above
    // the row and the strip beside close, below the buttons, so a press on a
    // button itself stays the button's.
    MouseArea {
        id: edgeReach

        readonly property WindowButton hoveredButton: edgeReach.containsMouse
            ? edgeReach.buttonAt(edgeReach.mouseX) : null

        // The area starts at the row's leading edge, so x is along the row.
        function buttonAt(x: real): WindowButton {
            if (x < minimizeButton.x + minimizeButton.width)
                return minimizeButton
            if (x < maximizeButton.x + maximizeButton.width)
                return maximizeButton
            return closeButton
        }

        objectName: "windowButtonsEdgeReach"
        z: -1
        visible: group.showing && (group.topReach > 0 || group.trailingReach > 0)
        x: row.x
        y: row.y - group.topReach
        width: row.width + group.trailingReach
        height: row.height + group.topReach
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton
        onClicked: mouse => edgeReach.buttonAt(mouse.x).clicked()
    }
}
