// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import Niratan

T.Menu {
    id: control

    // A surface of its own, also when a glass panel opens it.
    Ground.glass: false

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)

    margins: 0
    padding: Theme.menuPadding
    overlap: 5

    delegate: MenuItem {}

    contentItem: ListView {
        implicitHeight: contentHeight
        model: control.contentModel
        interactive: Window.window
                     ? contentHeight + control.topPadding + control.bottomPadding > control.height
                     : false
        clip: true
        currentIndex: control.currentIndex

        T.ScrollIndicator.vertical: ScrollIndicator {}
    }

    background: FloatingBackground {
        implicitWidth: Theme.menuMinimumWidth
        implicitHeight: Theme.menuMinimumHeight
    }

    MenuMotion {
        id: motion

        menu: control
    }

    transformOrigin: motion.origin
    enter: motion.enter
    exit: motion.exit

    // Modal, so the click that closes it does nothing beneath, without a dim. A
    // submenu belongs to its open parent menu, which already is.
    modal: !(control.parent instanceof T.MenuItem)
    T.Overlay.modal: Item {}
}
