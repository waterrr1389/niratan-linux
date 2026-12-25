// SPDX-License-Identifier: GPL-3.0-or-later
//
// The frame MainWindow, ReaderWindow and VideoWindow share.
//
// The window is frameless unless WindowChrome.systemTitleBar. Each window says
// where its title bar is with a TitleBarArea. Moving and resizing go through the
// window manager so KWin keeps snapping, tiling and moving between screens.
// systemMoveRequested and systemResizeRequested are emitted just before the
// window manager is asked, so a test can observe a request the offscreen
// platform cannot carry out.
//
// While framed (WindowFrame.framed: windowed and not tiled), the window draws
// its shadow, rounded corners (square on the video window) and hairline;
// otherwise it is square without them.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import Niratan

ApplicationWindow {
    id: chromeWindow

    readonly property bool customChrome: !WindowChrome.systemTitleBar
    // Whether the window's own title bar and its buttons are there: frameless
    // and not full screen.
    readonly property bool titleBarShown: chromeWindow.customChrome
                                          && chromeWindow.visibility !== Window.FullScreen
    // The strip along the top that moves the window, also where a surface
    // covers the page (WindowDragArea).
    property real titleBarHeight: Theme.windowTitleBarHeight
    // The room the title strip and the window buttons' group take at the top
    // of a window without a toolbar row: overlays in the buttons' corner
    // start below it.
    readonly property real titleBarRoom: chromeWindow.titleBarShown
        ? Math.max(Theme.windowTitleBarHeight, Theme.windowButtonsInset + Theme.toolbarItemHeight)
        : 0

    // The window's surface colour; the window paints it itself, rounded,
    // while framed, and leaves its own colour transparent around the
    // corners.
    property color surfaceColor: Theme.windowBackground
    // Whether a framed window rounds its corners; the video window keeps
    // square ones, so its stage never draws through a layer.
    property bool roundCorners: true
    readonly property bool framed: frame.framed
    readonly property real frameRadius: chromeWindow.framed && chromeWindow.roundCorners
                                        ? Theme.windowRadius : 0
    // The corner mask is a MultiEffect layer, which the software scene graph
    // of the offscreen and VNC platforms cannot draw (the whole window comes
    // out black): there the content is not clipped, so renders still show it.
    readonly property bool canMaskCorners: frameSurface.GraphicsInfo.api !== GraphicsInfo.Software

    // The windows' content lies inside the frame, in the item that plays the
    // open motion.
    default property alias content: frameContent.data
    // Everything the window shows beneath its popups.
    readonly property Item surfaceItem: frameSurface

    // Whether a dialog (style/Dialog.qml) is open over the window.
    property bool dialogOpen: false

    signal systemMoveRequested()
    signal systemResizeRequested(int edges)

    flags: chromeWindow.customChrome ? Qt.Window | Qt.FramelessWindowHint : Qt.Window
    // A frameless window stays transparent in every state and its surface
    // paints the colour: on KDE Wayland a window that turned opaque while
    // maximised kept black corners once restored and rounded again.
    color: chromeWindow.customChrome ? "transparent" : chromeWindow.surfaceColor

    // Shown from hidden, the content plays its open motion; a restore from
    // minimised or a change between windowed, maximised and full screen
    // keeps the window visible and plays nothing.
    onVisibleChanged: {
        if (chromeWindow.visible)
            openSpring.reset(0)
    }

    WindowFrame {
        id: frame

        objectName: "windowFrameState"
        window: chromeWindow
        wanted: chromeWindow.customChrome
        active: chromeWindow.active
        radius: chromeWindow.roundCorners ? Theme.windowRadius : 0
        blur: Theme.windowShadowBlur
        offset: Theme.windowShadowOffset
        color: Theme.shadow
        activeOpacity: Theme.windowShadowOpacity
        inactiveOpacity: Theme.windowShadowInactiveOpacity
    }

    // The window's surface and everything the window holds, clipped to the
    // rounded corners through a layer only while they are rounded. The mask
    // and the hairline have the continuous corners of ContinuousRectangle,
    // which KWin's shadow (WindowFrame) follows too; the surface itself is a
    // plain Rectangle, whose circular corners lie outside the continuous
    // ones, so the mask cuts it to the same outline without repainting a
    // window-sized image on every resize.
    Rectangle {
        id: frameSurface

        objectName: "windowFrame"
        anchors.fill: parent
        radius: chromeWindow.frameRadius
        color: chromeWindow.customChrome ? chromeWindow.surfaceColor : "transparent"
        layer.enabled: frameSurface.radius > 0 && chromeWindow.canMaskCorners
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: frameMask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
        }

        // Animate only the content, briefly, to avoid doubling KWin's window
        // opening effect. The surface, input and focus are ready immediately.
        RoundedBody {
            id: frameContent

            objectName: "windowContent"
            property real openProgress
            Spring on openProgress {
                id: openSpring
                to: 1
                preset: Spring.Smooth
            }

            anchors.fill: parent
            radius: frameSurface.radius
            opacity: frameContent.openProgress
            transform: Translate {
                y: (1 - frameContent.openProgress) * Theme.chromeOpenRise
            }
        }
    }

    ContinuousRectangle {
        id: frameMask

        anchors.fill: parent
        radius: frameSurface.radius
        visible: false
        layer.enabled: frameSurface.radius > 0 && chromeWindow.canMaskCorners
    }

    // The hairline along the window's edge, above the content.
    ContinuousRectangle {
        objectName: "windowHairline"
        anchors.fill: parent
        z: 1
        radius: frameSurface.radius
        visible: chromeWindow.framed
        color: "transparent"
        border.width: Theme.cardBorderWidth
        border.color: Theme.cardStroke
    }

    function toggleMaximized() {
        if (chromeWindow.visibility === Window.Maximized)
            chromeWindow.showNormal()
        else
            chromeWindow.showMaximized()
    }

    function startMove() {
        chromeWindow.systemMoveRequested()
        chromeWindow.startSystemMove()
        WindowChrome.releasePress(chromeWindow)
    }

    function startResize(edges: int) {
        chromeWindow.systemResizeRequested(edges)
        chromeWindow.startSystemResize(edges)
        // Later, as the grip takes the press only after its handler.
        Qt.callLater(WindowChrome.releasePress, chromeWindow)
    }

    // One grip of the resize band: a press on it resizes from `edges`. It
    // takes input and shows its cursor only while the band is active.
    component ResizeGrip: Item {
        id: grip

        required property int edges
        property bool active: false

        objectName: "windowResizeEdge"
        enabled: grip.active
        visible: grip.active

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton
            cursorShape: (grip.edges === (Qt.TopEdge | Qt.LeftEdge)
                          || grip.edges === (Qt.BottomEdge | Qt.RightEdge)) ? Qt.SizeFDiagCursor
                       : (grip.edges === (Qt.TopEdge | Qt.RightEdge)
                          || grip.edges === (Qt.BottomEdge | Qt.LeftEdge)) ? Qt.SizeBDiagCursor
                       : (grip.edges === Qt.LeftEdge || grip.edges === Qt.RightEdge)
                         ? Qt.SizeHorCursor : Qt.SizeVerCursor
            onPressed: (grip.Window.window as ChromeWindow)?.startResize(grip.edges)
        }
    }

    // A corner: the band's square plus windowResizeCorner along each
    // adjoining edge, as two strips meeting in the corner of its parent.
    component ResizeCorner: Item {
        id: corner

        required property int edges
        property bool active: false
        readonly property bool atRight: (corner.edges & Qt.RightEdge) !== 0
        readonly property bool atBottom: (corner.edges & Qt.BottomEdge) !== 0

        anchors.left: corner.atRight ? undefined : parent.left
        anchors.right: corner.atRight ? parent.right : undefined
        anchors.top: corner.atBottom ? undefined : parent.top
        anchors.bottom: corner.atBottom ? parent.bottom : undefined
        width: Theme.windowResizeBand + Theme.windowResizeCorner
        height: corner.width

        ResizeGrip {
            edges: corner.edges
            active: corner.active
            y: corner.atBottom ? corner.height - height : 0
            width: corner.width
            height: Theme.windowResizeBand
        }
        ResizeGrip {
            edges: corner.edges
            active: corner.active
            x: corner.atRight ? corner.width - width : 0
            width: Theme.windowResizeBand
            height: corner.height
        }
    }

    // For the Close of a dialog: above every page the window holds, and around
    // the dialogs' overlay, which hides the pointer from its siblings.
    SecondClickShield {
        parent: chromeWindow.Overlay.overlay.parent
        z: 1
        open: chromeWindow.dialogOpen
    }

    // Above every page the window holds; it takes presses only on its grips.
    Item {
        id: resizeBand

        readonly property bool active: chromeWindow.customChrome
                                       && chromeWindow.visibility === Window.Windowed
        readonly property int reach: Theme.windowResizeBand + Theme.windowResizeCorner

        anchors.fill: parent
        z: 1

        ResizeGrip {
            edges: Qt.LeftEdge
            active: resizeBand.active
            y: resizeBand.reach
            width: Theme.windowResizeBand
            height: resizeBand.height - 2 * resizeBand.reach
        }
        ResizeGrip {
            edges: Qt.RightEdge
            active: resizeBand.active
            x: resizeBand.width - width
            y: resizeBand.reach
            width: Theme.windowResizeBand
            height: resizeBand.height - 2 * resizeBand.reach
        }
        ResizeGrip {
            edges: Qt.TopEdge
            active: resizeBand.active
            x: resizeBand.reach
            width: resizeBand.width - 2 * resizeBand.reach
            height: Theme.windowResizeBand
        }
        ResizeGrip {
            edges: Qt.BottomEdge
            active: resizeBand.active
            x: resizeBand.reach
            y: resizeBand.height - height
            width: resizeBand.width - 2 * resizeBand.reach
            height: Theme.windowResizeBand
        }
        ResizeCorner { edges: Qt.TopEdge | Qt.LeftEdge; active: resizeBand.active }
        ResizeCorner { edges: Qt.TopEdge | Qt.RightEdge; active: resizeBand.active }
        ResizeCorner { edges: Qt.BottomEdge | Qt.LeftEdge; active: resizeBand.active }
        ResizeCorner { edges: Qt.BottomEdge | Qt.RightEdge; active: resizeBand.active }
    }
}
