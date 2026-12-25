// SPDX-License-Identifier: GPL-3.0-or-later
//
// A lookup card for a page without a cue or a reading position: at most one
// card with its models, opened with lookup() and closed with close(). A
// selection inside it is looked up in the same card as one more history step.
// The card shows its action bar while `popupActionBar` is on or it has history,
// so nested steps stay navigable with default settings.
//
// Fill the page with this item, above what the card may cover.

pragma ComponentBehavior: Bound

import QtQuick
import Niratan

FocusScope {
    id: host

    // The mining model whose command ran last in the card, for a toast.
    property MiningViewModel toastMining: cardMining
    readonly property bool open: cardModel.hasResults
    // The beginning of the looked-up text that the entries are for.
    readonly property string matchedText: cardModel.matchedText
    property string cardObjectName: "lookupCard"
    // A lookup needs entries for the whole text, not only for its beginning.
    property alias wholeQuery: cardModel.wholeQuery

    // What a mined card names as its source; both may be empty.
    property string documentTitle
    property string coverPath

    // The card's last mining request id: a rebuilt card continues after it,
    // so replies still pending on cardMining cannot settle its requests.
    property int miningRequest: 0
    // Where the looked-up text sits, in this item's coordinates.
    property rect anchor
    // Whether the card exists: from its first results until its exit ends.
    property bool kept: false

    // A mining command of the card ran.
    signal commandIssued()
    // The card's close control or Escape; the owner closes the card.
    signal dismissRequested()

    // A lookup without entries leaves no card; `open` tells right after it.
    function lookup(text: string, sentence: string, anchor: rect): void {
        cardMining.setContext(sentence, host.documentTitle, "", host.coverPath)
        cardModel.lookup(text)
        // Without entries an open card closes where it is.
        if (cardModel.hasResults)
            host.anchor = anchor
    }

    function close(): void {
        cardModel.clear()
    }

    // A shortcut, because a web view with the keyboard keeps Escape to itself.
    Shortcut {
        sequence: "Esc"
        enabled: host.open
        onActivated: host.dismissRequested()
    }

    DictionaryPopupModel {
        id: cardModel
        dark: Theme.dark
        background: Theme.popupBackground
        textColor: Theme.popupText
        accent: Theme.popupAccent
    }

    MiningViewModel {
        id: cardMining
    }

    Component {
        id: stepMiningComponent

        MiningViewModel {
        }
    }

    // The card exists only while it has results or is closing, so the page
    // holds no second document, bridge or audio menu without one. The card
    // clears kept when its exit ends.
    Connections {
        target: cardModel

        function onHtmlChanged() {
            if (cardModel.hasResults) {
                WebProfileSetup.prepare()
                host.kept = true
            }
        }
    }

    Repeater {
        model: host.kept ? 1 : 0

        ReaderLookupSurface {
            id: cardSurface

            objectName: host.cardObjectName
            vertical: false
            fullWidth: false
            shown: cardModel.hasResults
            popupModel: cardModel
            miningModel: cardMining
            selectionAnchor: host.anchor
            // A nested step mines the selection's sentence.
            stepMining: sentence => {
                const stepModel = stepMiningComponent.createObject(host) as MiningViewModel
                stepModel.setContext(sentence, host.documentTitle, "", host.coverPath)
                return stepModel
            }
            releaseMining: stepModel => {
                if (host.toastMining === stepModel)
                    host.toastMining = cardMining
                // A mine still in flight toasts on the card's own model.
                stepModel.setFeedbackTarget(cardMining)
                stepModel.destroy()
            }
            Component.onCompleted: {
                cardSurface.lastMiningRequest = host.miningRequest
                showResults(cardModel.html)
            }
            onLastMiningRequestChanged: host.miningRequest =
                Math.max(host.miningRequest, cardSurface.lastMiningRequest)
            onDismissRequested: host.dismissRequested()
            onExitFinished: host.kept = false
            onCommandIssued: {
                host.toastMining = cardSurface.activeMining
                host.commandIssued()
            }

            Connections {
                target: cardModel

                function onHtmlChanged() {
                    if (cardModel.hasResults)
                        cardSurface.showResults(cardModel.html)
                }
            }
        }
    }

    SecondClickShield {
        open: cardModel.hasResults
    }
}
