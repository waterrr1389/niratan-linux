// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import Niratan

T.MenuSeparator {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)

    padding: Theme.menuSeparatorPadding
    leftPadding: Theme.menuSeparatorPaddingHorizontal
    rightPadding: Theme.menuSeparatorPaddingHorizontal

    contentItem: Rectangle {
        implicitWidth: Theme.menuSeparatorWidth
        implicitHeight: Theme.menuSeparatorThickness
        color: Theme.separator
    }
}
