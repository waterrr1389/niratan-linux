// SPDX-License-Identifier: GPL-3.0-or-later
//
// Dialog buttons in the Niratan control style: push buttons at the trailing
// edge in the macOS order, the cancelling button before the default one,
// which is drawn with the accent fill.
import QtQuick
import QtQuick.Templates as T
import Niratan

T.DialogButtonBox {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)

    contentWidth: (contentItem as ListView)?.contentWidth
    spacing: Theme.dialogButtonBoxSpacing
    padding: Theme.dialogButtonBoxPadding
    topPadding: Theme.dialogButtonBoxTopPadding
    alignment: Qt.AlignRight
    buttonLayout: T.DialogButtonBox.MacLayout

    delegate: Button {
        prominent: T.DialogButtonBox.buttonRole === T.DialogButtonBox.AcceptRole
                   || T.DialogButtonBox.buttonRole === T.DialogButtonBox.YesRole
    }

    contentItem: ListView {
        implicitWidth: contentWidth
        model: control.contentModel
        spacing: control.spacing
        orientation: ListView.Horizontal
        boundsBehavior: Flickable.StopAtBounds
        snapMode: ListView.SnapToItem
    }

    background: Item {
        implicitHeight: Theme.controlHeight
    }
}
