// SPDX-License-Identifier: GPL-3.0-or-later
//
// Back, Forward and Close of a lookup card: one slim row for the reader's and
// the video's cards. The glyphs line up with the sides of the results' text.

import QtQuick
import Niratan

Item {
    id: bar

    required property DictionaryPopupModel popupModel
    property real controlWidth: Theme.lookupActionWidth

    signal closeRequested()

    objectName: "lookupActionBar"

    component Action: LookupControl {
        id: action

        width: bar.controlWidth
        height: Math.min(Theme.lookupActionBarHeight, bar.height)
        anchors.verticalCenter: parent.verticalCenter
        Accessible.role: Accessible.Button
        Accessible.onPressAction: action.activated()
    }

    Action {
        id: back

        objectName: "lookupBackButton"
        anchors.left: parent.left
        active: bar.popupModel.canGoBack
        Accessible.name: qsTr("Back")
        symbol: "chevron.left"
        onActivated: bar.popupModel.navigateBack()
    }

    Action {
        objectName: "lookupForwardButton"
        anchors.left: back.right
        active: bar.popupModel.canGoForward
        Accessible.name: qsTr("Forward")
        symbol: "chevron.right"
        onActivated: bar.popupModel.navigateForward()
    }

    Action {
        objectName: "lookupCloseButton"
        anchors.right: parent.right
        Accessible.name: qsTr("Close lookup")
        symbol: "xmark"
        onActivated: bar.closeRequested()
    }
}
