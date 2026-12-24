// SPDX-License-Identifier: GPL-3.0-or-later
//
// The web view that shows a generated dictionary document, with the app's own
// scroll bar in the page's side padding. Placement and size
// stay with the caller. A popup that sizes the view subtracts `heightStep` from
// its height, so the page gets the current size when the view shows.

import QtQuick
import QtQuick.Controls
import QtWebChannel
import QtWebEngine
import Niratan

WebEngineView {
    id: view

    required property QtObject bridge
    required property QtObject popupModel
    required property QtObject miningModel
    property real popupScale: 1
    // A new document must not consume outstanding replies for the old one.
    property int lastMiningRequest: 0
    property bool loadingPopupDocument: false

    // Chromium drops a resize the view gets while hidden, and a hidden popup
    // follows every window resize, so its first page kept a stale height past
    // the card. A one pixel step on showing hands the page the current size.
    readonly property int heightStep: view.resyncSize ? 1 : 0
    property bool resyncSize: false

    function showDocument(html: string): void {
        view.loadingPopupDocument = true
        view.url = PopupDocuments.publish(view, html)
    }

    // A closed popup keeps no document, so a reopened one never shows or
    // answers for its previous lookup while the new document loads.
    function clearDocument(): void {
        view.loadingPopupDocument = false
        view.url = "about:blank"
    }

    onVisibleChanged: {
        if (!view.visible)
            return
        view.resyncSize = true
        // A method of the view, so a view destroyed meanwhile is skipped.
        Qt.callLater(view.endResync)
    }

    function endResync(): void {
        view.resyncSize = false
    }
    // The colours change one by one, so they are applied together.
    function applyTheme(): void {
        view.runJavaScript(view.popupModel.themeScript)
    }

    Connections {
        target: view.popupModel
        ignoreUnknownSignals: true
        function onThemeChanged() {
            Qt.callLater(view.applyTheme)
        }
    }

    // The page hides its own bar, which would take a column beside the text.
    ScrollBar {
        id: bar

        readonly property real pageHeight: Math.max(1, view.contentsSize.height)

        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        // Above the page's item, which the view adds later.
        z: 1
        size: Math.min(1, view.height / bar.pageHeight)
        visible: bar.size < 1

        Binding on position {
            when: !bar.pressed
            // Dragging starts from where the page is.
            restoreMode: Binding.RestoreNone
            value: view.scrollPosition.y / bar.pageHeight
        }

        onPositionChanged: {
            if (bar.pressed)
                view.runJavaScript("document.scrollingElement.scrollTop = " + bar.position
                                   + " * document.scrollingElement.scrollHeight")
        }
    }

    // A document that loads starts at its top, which is no scrolling.
    onScrollPositionChanged: {
        if (view.loading)
            return
        bar.active = true
        scrollEnd.restart()
    }

    Timer {
        id: scrollEnd

        interval: 100
        onTriggered: bar.active = bar.hovered || bar.pressed
    }

    onPopupScaleChanged: view.runJavaScript("document.documentElement.style.zoom = " + view.popupScale)

    webChannel: WebChannel {
        registeredObjects: [view.bridge]
    }
    onNavigationRequested: function(request) {
        // The generated shell is the only document that may own the bridge.
        const popupDocument = view.loadingPopupDocument && request.isMainFrame
            && PopupDocuments.isDocument(view, request.url)
        if (popupDocument)
            view.loadingPopupDocument = false
        else if (request.url.toString() !== "about:blank")
            request.reject()
    }
    // The web view's own menu is only there to copy selected text.
    onContextMenuRequested: function(request) {
        request.accepted = request.selectedText.length === 0
    }
    onLoadingChanged: function(loadRequest) {
        // A mouse's Back button would return to the empty document, which loads
        // without a navigation request.
        if (loadRequest.status === WebEngineView.LoadSucceededStatus)
            view.history.clear()
        if (loadRequest.status === WebEngineView.LoadSucceededStatus && view.visible) {
            view.runJavaScript("document.documentElement.style.zoom = " + view.popupScale
                + "; window.hoshiMiningRequestBase = " + view.lastMiningRequest
                + "; window.hoshiMiningOptions = " + JSON.stringify(view.miningModel.popupMiningOptions())
                + ";\n" + view.popupModel.themeScript + view.popupModel.bridgeScript)
        }
    }
}
