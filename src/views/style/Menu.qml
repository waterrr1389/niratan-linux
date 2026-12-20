// SPDX-License-Identifier: GPL-3.0-or-later
//
// Menu in the Niratan control style, after macOS menus: a rounded floating
// surface with a little inner padding around compact rows.
import QtQuick
import QtQuick.Templates as T
import Niratan

T.Menu {
    id: control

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

    // A menu grows from the point it was opened at, so its rows stay next
    // to the pointer, and closes at once (MenuMotion.qml).
    MenuMotion {
        id: motion

        menu: control
    }

    transformOrigin: motion.origin
    enter: motion.enter
    exit: motion.exit

    T.Overlay.modal: ModalDim {}
}
