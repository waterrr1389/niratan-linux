// SPDX-License-Identifier: GPL-3.0-or-later
//
// The video lookup popup surface, following Features/Popup/PopupView.swift
// (popupContent, the action bar, onTapOutside and the close gesture), Features/Popup/PopupModels.swift (PopupLayout:
// popupPadding 4, screenBorderPadding 6, showOnRight, showBelow, width,
// height, position), VideoPlayerScreen.swift (popupView: isVertical false,
// isFullWidth false, bottomInset from VideoControlsMetrics and the mining
// context provider) and VideoControlsView.swift (VideoControlsMetrics:
// popupBottomInset 56 floating, 28 compactBottom).
//
// The card, its web view, the dictionary bridge and the mining connections
// are the shared LookupCard (src/views/reader/LookupCard.qml); only the
// placement and the action bar are the video's: width is
// min(viewportWidth - 12, popupWidth), the space is below or above the cue
// rectangle by 4 px, showBelow is
// spaceBelow >= spaceAbove || spaceBelow >= popupHeight, the height is
// min(max(0, space - 6), popupHeight), x starts at the cue rectangle's left
// edge clamped to the viewport with a 6 px border, and y starts at the cue's
// bottom when shown below (else its top) and is clamped with bottomInset.
// Scale, transparency and action bar come from the reader popup settings
// (Decision D5). There is no swipe to dismiss: the Mac's swipeDismissJs is
// empty, so the gesture does nothing there either.
//
// prepareMining runs before each mine so the page sets the video mining
// context on the mining view model of the step shown (activeMining) first.
//
// A selection inside the document (PopupWebView.Coordinator.didReceive) is
// looked up in this same card as one more history step
// (DictionaryPopupModel.lookupSelection); the card keeps its place. This is an
// owner decision that departs from PopupPresentationCoordinator.present,
// which opens a child popup on top. Each nested step mines as that child does,
// with its own MiningViewModel the layer creates for the selection's sentence
// (stepMining) and disposes of when the step leaves the history
// (releaseMining). The action bar carries the history chevrons before Close
// and appears for history as well (PopupView.actionBar).

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

// PopupView.body: the shared lookup card (LookupCard.qml) with the video's
// placement and action bar.
LookupCard {
    id: surface
    objectName: "videoLookupSurface"

    // Floating control bar 56; compact bottom bar 28.
    property real bottomInset: 56
    // Called before the popup's mine command reaches mineEntry.
    property var prepareMining: null

    signal dismissRequested()
    // The popup sent a mine command; its capture owns the model until
    // replyReady (PopupView.mineEntry's task outlives the popup).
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

    // PopupView.swift places the action bar outside the scaled results: back
    // and forward at the leading edge, Close at the trailing one.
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
