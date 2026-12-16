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

    // A menu fades in briefly, with no scale so the rows stay under the
    // pointer that opened it. It closes at once: a closing menu that lingers
    // would delay the chosen action's result and overlap the next menu.
    enter: Transition {
        NumberAnimation {
            property: "opacity"
            from: 0
            to: 1
            duration: Theme.motionPress
            easing.type: Theme.easingStandard
        }
    }

    exit: null

    T.Overlay.modal: Rectangle {
        color: Theme.shadow
    }
}
