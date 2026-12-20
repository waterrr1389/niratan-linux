// SPDX-License-Identifier: GPL-3.0-or-later
//
// The video lookup popup surface: LookupCard with the video's placement and
// action bar. The card goes below or above the cue rectangle, whichever fits,
// stays inside the viewport and clear of bottomInset. There is no swipe to
// dismiss.
//
// prepareMining runs before each mine so the page sets the video mining
// context on the mining view model of the step shown (activeMining) first.
//
// A selection inside the document is looked up in this same card as one more
// history step instead of a child popup on top; the card keeps its place. Each
// nested step mines with its own MiningViewModel the layer creates for the
// selection's sentence (stepMining) and disposes of when the step leaves the
// history (releaseMining).

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

LookupCard {
    id: surface
    objectName: "videoLookupSurface"
    videoMotion: true

    // Floating control bar 56; compact bottom bar 28.
    property real bottomInset: 56
    // Called before the popup's mine command reaches mineEntry.
    property var prepareMining: null

    signal dismissRequested()
    // The popup sent a mine command; its capture owns the model until
    // replyReady, which may outlive the popup.
    signal mineStarted(int requestId)

    readonly property real viewportWidth: surface.parent ? surface.parent.width : 0
    readonly property real viewportHeight: surface.parent ? surface.parent.height : 0
    readonly property real spaceAbove: surface.selectionAnchor.y - surface.gap
    readonly property real spaceBelow: surface.viewportHeight - surface.bottomInset
        - (surface.selectionAnchor.y + surface.selectionAnchor.height) - surface.gap
    readonly property bool showBelow: surface.spaceBelow >= surface.spaceAbove
        || surface.spaceBelow >= ReaderViewModel.popupHeight

    width: Math.max(Theme.lookupMinimumExtent, Math.min(surface.viewportWidth - Theme.lookupBorderInsets,
                                ReaderViewModel.popupWidth))
    height: Math.max(Theme.lookupMinimumExtent, Math.min(Math.max(0, (surface.showBelow ? surface.spaceBelow
                                                              : surface.spaceAbove)
                                          - surface.borderInset),
                                 ReaderViewModel.popupHeight))
    x: Math.max(surface.borderInset, Math.min(surface.viewportWidth - surface.width
                                              - surface.borderInset, surface.selectionAnchor.x))
    y: {
        const top = surface.showBelow
            ? surface.selectionAnchor.y + surface.selectionAnchor.height + surface.gap
            : surface.selectionAnchor.y - surface.gap - surface.height
        return Math.max(surface.borderInset,
                        Math.min(surface.viewportHeight - surface.bottomInset
                                 - surface.borderInset - surface.height, top))
    }

    resultsAnchor: actionBar
    prepareMine: requestId => {
        surface.mineStarted(requestId)
        if (surface.prepareMining)
            surface.prepareMining()
    }

    function showResults(html: string): void {
        surface.showDocument(html)
    }

    // The action bar sits outside the scaled results.
    Item {
        id: actionBar
        objectName: "lookupActionBar"
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.lookupContentInset
        height: visible ? Math.min(Theme.lookupControlHeight,
                                   Math.max(0, parent.height - Theme.lookupContentInsets)) : 0
        visible: surface.showsActionBar

        LookupControl {
            id: backButton
            objectName: "lookupBackButton"
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            active: surface.popupModel.canGoBack
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Back")
            symbol: "chevron.left"
            onActivated: surface.popupModel.navigateBack()
        }

        LookupControl {
            id: forwardButton
            objectName: "lookupForwardButton"
            anchors.left: backButton.right
            anchors.verticalCenter: parent.verticalCenter
            active: surface.popupModel.canGoForward
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Forward")
            symbol: "chevron.right"
            onActivated: surface.popupModel.navigateForward()
        }

        LookupControl {
            objectName: "lookupCloseButton"
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Close lookup")
            symbol: "xmark"
            onActivated: surface.dismissRequested()
        }
    }
}
