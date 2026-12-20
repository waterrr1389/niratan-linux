// SPDX-License-Identifier: GPL-3.0-or-later
//
// Nested steps mine without a Sasayaki cue, and only the root lookup pauses or
// resumes playback. The Sasayaki controls of the root lookup's cue stay at every
// step under the root's rule (a cue and audio), so the bar keeps its shape while
// navigating.
//
// The card is solid in both popupDisableTransparency states: the setting keeps its
// stored value but the popup is never translucent. Phosphor has no forward.frame
// glyph, so the Sasayaki jump control draws forward.fill.

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

LookupCard {
    id: surface

    clip: true

    // Absent on the dictionary page, which has no audiobook.
    property SasayakiViewModel player: null
    // The cue captured at selection time and the pause this lookup recorded.
    property var popupCue: ({})
    property bool wasPaused: false
    // The root lookup's cue, which the controls play at every step; a
    // closing card has none.
    readonly property bool hasPopupCue: shown && popupCue.id !== undefined
    readonly property bool showsSasayakiControls: hasPopupCue && player !== null && player.hasAudio
    // LookupCard's showsActionBar holds on the dictionary page too, so nested
    // steps can always be navigated.
    readonly property bool showsControls: showsActionBar || showsSasayakiControls
    readonly property bool cuePlaying: player !== null && (player.playing || wasPaused)
    signal dismissRequested(bool resumePausedPlayback)

    // The surface is positioned in reader coordinates.
    readonly property real leftSpace: selectionAnchor.x - gap
    readonly property real anchorRight: selectionAnchor.x + selectionAnchor.width
    readonly property real anchorBottom: selectionAnchor.y + selectionAnchor.height
    readonly property real rightSpace: (parent ? parent.width : 0) - anchorRight - gap
    readonly property real aboveSpace: selectionAnchor.y - gap
    readonly property real belowSpace: (parent ? parent.height : 0) - anchorBottom - gap
    readonly property bool placeRight: rightSpace >= leftSpace || rightSpace >= ReaderViewModel.popupWidth
    readonly property bool placeBelow: belowSpace >= aboveSpace || belowSpace >= ReaderViewModel.popupHeight
    property bool fullWidth: ReaderViewModel.popupFullWidth
    property bool vertical: ReaderViewModel.verticalWriting
    readonly property real insetWidth: (parent ? parent.width : 0) - 2 * borderInset
    readonly property real insetHeight: (parent ? parent.height : 0) - 2 * borderInset

    function showResults(html: string): void {
        // Playback pauses only once results exist.
        if (player !== null && player.playing)
            wasPaused = player.pauseForLookup()
        surface.showDocument(html)
    }

    // The selection's offset picks the cue of the reader's current chapter before
    // the popup is built.
    function captureCue(): void {
        popupCue = ReaderViewModel.lookupOffset >= 0
            ? player.findPopupCue(ReaderViewModel.chapterIndex, ReaderViewModel.lookupOffset)
            : ({})
    }

    // Only a recorded pause resumes, and every close forgets it.
    function dismiss(resumePausedPlayback: bool): void {
        const recorded = wasPaused
        wasPaused = false
        if (resumePausedPlayback && player !== null)
            player.resumeAfterLookup(recorded)
    }

    // The header control clears the remembered pause before toggling.
    function togglePlayback(): void {
        wasPaused = false
        player.togglePlayback()
    }

    // All three stop word audio first.
    function replayCue(): void {
        if (!hasPopupCue)
            return
        surface.popupModel.stopWordAudio()
        player.playCue(popupCue.id, true)
    }

    function toggleCuePlayback(): void {
        if (!hasPopupCue)
            return
        surface.popupModel.stopWordAudio()
        if (wasPaused)
            wasPaused = false
        else
            player.togglePlayback()
    }

    // Jumping syncs the bookmark at the cue's reader progress, plays without a
    // stop, and closes without resuming.
    function jumpToCue(): void {
        if (!hasPopupCue)
            return
        const cue = popupCue
        surface.popupModel.stopWordAudio()
        if (cue.chapterIndex !== ReaderViewModel.chapterIndex)
            player.prepareTransition()
        ReaderViewModel.syncBookmarkToProgress(cue.chapterIndex, cue.progress)
        player.playCue(cue.id, false)
        surface.dismissRequested(false)
    }

    Connections {
        target: surface.miningModel
        function onSasayakiAudioRequested(cueId, sentence, format, bitrate) {
            surface.player.requestCueAudio(cueId, sentence, format, bitrate)
        }
    }

    Connections {
        target: surface.player
        function onCueAudioReady(data) {
            surface.miningModel.sasayakiAudioReady(data,
                                                   ReaderViewModel.installSasayakiAudio(data))
        }
    }

    resultsAnchor: controlsDivider
    // The selection's cue goes with the mine, and an empty id means this step has
    // no cue audio.
    prepareMine: () => surface.activeMining.setSasayakiCue(
        surface.atRoot && surface.popupCue.id !== undefined ? surface.popupCue.id : "")

    width: Math.max(Theme.lookupMinimumExtent, fullWidth ? insetWidth : Math.min(ReaderViewModel.popupWidth, vertical
                    ? Math.min(parent.width, Math.max(leftSpace, rightSpace) - borderInset) : insetWidth))
    height: Math.max(Theme.lookupMinimumExtent, Math.min(ReaderViewModel.popupHeight, insetHeight,
                     vertical || fullWidth ? insetHeight : (placeBelow ? belowSpace : aboveSpace) - borderInset))
    x: fullWidth ? Math.max(0, (parent.width - width) / 2)
       : vertical ? Math.max(0, Math.min(parent.width - width, placeRight
                             ? anchorRight + gap : selectionAnchor.x - gap - width))
       : Math.max(0, Math.min(parent.width - width, Math.max(borderInset,
                             Math.min(parent.width - width - borderInset, selectionAnchor.x))))
    y: Math.max(0, Math.min(parent.height - height, Math.max(borderInset,
                Math.min(parent.height - height - borderInset, fullWidth
                         ? parent.height : vertical ? selectionAnchor.y : placeBelow
                         ? anchorBottom + gap : selectionAnchor.y - gap - height))))
    // One row above the results; the Sasayaki controls replace the bar and share
    // its row with the chevrons and Close when the action bar is on.
    Item {
        id: controlsRow

        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: Theme.lookupContentInset
        height: surface.showsControls
                ? Math.min(Theme.lookupControlBarHeight,
                           Math.max(0, surface.height - Theme.lookupContentInsets))
                : 0

        // Centring the Sasayaki row over the action bar would put Jump over Close's
        // leading edge at 320 px. The row keeps Close's slot free on both sides and
        // narrows its spacing to fit; in a popup too narrow even for that, every control
        // narrows so all of them stay whole and none overlaps another.
        readonly property int controlCount: (surface.showsSasayakiControls ? 3 : 0)
                                            + (surface.showsActionBar ? 3 : 0)
        readonly property real closeInset: surface.showsActionBar ? Theme.lookupCloseInset : 0
        // One device-independent pixel stays free beside the Sasayaki row so
        // rounding never lets neighbouring hit areas overlap.
        readonly property real controlWidth:
            Math.min(Theme.lookupControlWidth,
                     Math.max(0, (width - closeInset - 2) / Math.max(1, controlCount)))
        readonly property real closeReserve: surface.showsActionBar ? controlWidth + closeInset : 0
        // Back and forward sit at the leading edge, Close at the trailing one.
        readonly property real chevronReserve: surface.showsActionBar ? 2 * controlWidth : 0
        readonly property real middleWidth: width - chevronReserve - closeReserve

        Item {
            id: actionBar
            objectName: "lookupActionBar"
            anchors.fill: parent
            visible: surface.showsActionBar

            LookupControl {
                id: backButton
                objectName: "lookupBackButton"
                width: controlsRow.controlWidth
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                active: surface.popupModel.canGoBack
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Back")
                Accessible.onPressAction: surface.popupModel.navigateBack()
                symbol: "chevron.left"
                onActivated: surface.popupModel.navigateBack()
            }

            LookupControl {
                id: forwardButton
                objectName: "lookupForwardButton"
                width: controlsRow.controlWidth
                anchors.left: backButton.right
                anchors.verticalCenter: parent.verticalCenter
                active: surface.popupModel.canGoForward
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Forward")
                Accessible.onPressAction: surface.popupModel.navigateForward()
                symbol: "chevron.right"
                onActivated: surface.popupModel.navigateForward()
            }

            LookupControl {
                id: closeButton
                objectName: "lookupCloseButton"
                width: controlsRow.controlWidth
                anchors.right: parent.right
                anchors.rightMargin: Theme.lookupCloseInset
                anchors.verticalCenter: parent.verticalCenter
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Close lookup")
                Accessible.onPressAction: surface.dismissRequested(true)
                symbol: "xmark"
                onActivated: surface.dismissRequested(true)
            }
        }

        Item {
            id: sasayakiControls
            objectName: "lookupSasayakiControls"
            anchors.fill: parent
            visible: surface.showsSasayakiControls

            Row {
                anchors.verticalCenter: parent.verticalCenter
                x: controlsRow.chevronReserve + Math.max(0, (controlsRow.middleWidth - width) / 2)
                spacing: Math.max(0, Math.min(Theme.lookupControlSpacing,
                                              (controlsRow.middleWidth
                                               - 3 * controlsRow.controlWidth) / 2))

                LookupControl {
                    objectName: "lookupSasayakiReplay"
                    width: controlsRow.controlWidth
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Replay cue")
                    Accessible.onPressAction: surface.replayCue()
                    symbol: "arrow.clockwise"
                    onActivated: surface.replayCue()
                }

                LookupControl {
                    objectName: "lookupSasayakiPlayback"
                    width: controlsRow.controlWidth
                    Accessible.role: Accessible.Button
                    Accessible.name: surface.cuePlaying
                                     ? qsTr("Pause Sasayaki") : qsTr("Play Sasayaki")
                    Accessible.onPressAction: surface.toggleCuePlayback()
                    symbol: surface.cuePlaying ? "pause.fill" : "play.fill"
                    onActivated: surface.toggleCuePlayback()
                }

                LookupControl {
                    objectName: "lookupSasayakiJump"
                    width: controlsRow.controlWidth
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Jump to cue")
                    Accessible.onPressAction: surface.jumpToCue()
                    symbol: "forward.fill"
                    onActivated: surface.jumpToCue()
                }
            }
        }
    }

    Rectangle {
        id: controlsDivider

        anchors.top: controlsRow.bottom
        anchors.left: controlsRow.left
        anchors.right: controlsRow.right
        height: surface.showsControls ? Theme.hairlineWidth : 0
        visible: surface.showsControls
        color: Theme.separator
    }
}
