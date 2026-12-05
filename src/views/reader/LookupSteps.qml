// SPDX-License-Identifier: GPL-3.0-or-later
//
// The nested steps of a lookup card. A selection inside the card's document
// (PopupWebView.Coordinator.didReceive textSelected) is looked up in the same
// card as one more history step (DictionaryPopupModel.lookupSelection), an
// owner decision that departs from PopupPresentationCoordinator.present,
// which opens a child popup on top. A step mines as that child does, with its
// own MiningViewModel the host creates for the selection's sentence
// (stepMining) and disposes of once the step leaves the history
// (releaseMining, or destroy). activeMining is the model of the step shown
// now: the card's own (rootMining) at the root step.
//
// A lookup with entries renders them in place as popup.js redirect does
// (bridge.js hoshiShowSelectionStep); one without entries changes nothing.
// Every step model's mine replies reach the document, whichever step shows,
// so each pending promise settles; a note button goes to the document only
// while its step shows, because the entry index belongs to that step.
pragma ComponentBehavior: Bound

import QtQuick
import Niratan

QtObject {
    id: lookupSteps

    required property DictionaryPopupModel popupModel
    required property MiningViewModel rootMining
    property var stepMining: null
    property var releaseMining: null
    // Runs a script in the card's document.
    property var runJavaScript: null

    readonly property bool atRoot: lookupSteps.popupModel.step === undefined
    readonly property MiningViewModel activeMining: lookupSteps.atRoot
        || !lookupSteps.models[lookupSteps.popupModel.step]
        ? lookupSteps.rootMining : lookupSteps.models[lookupSteps.popupModel.step]

    // A step model's reply and its note button for the document.
    signal replyReady(int requestId, var payload)
    signal ankiNoteButtonRequested(int entryIndex, string noteId)

    // The nested steps' mining models by the step value the popup model holds.
    property var models: ({})
    property int lastStep: 0

    function select(text: string, sentence: string): void {
        if (!lookupSteps.stepMining)
            return
        const mining = lookupSteps.stepMining(sentence) as MiningViewModel
        const step = ++lookupSteps.lastStep
        lookupSteps.models[step] = mining
        mining.replyReady.connect(lookupSteps.replyReady)
        mining.ankiNoteButtonRequested.connect((entryIndex, noteId) => {
            if (lookupSteps.activeMining === mining)
                lookupSteps.ankiNoteButtonRequested(entryIndex, noteId)
        })
        const count = lookupSteps.popupModel.lookupSelection(text, step)
        if (count > 0)
            lookupSteps.runJavaScript("window.hoshiShowSelectionStep(" + count + ")")
        else
            lookupSteps.release(step)
    }

    function release(step: int): void {
        const mining = lookupSteps.models[step]
        if (!mining)
            return
        delete lookupSteps.models[step]
        if (lookupSteps.releaseMining)
            lookupSteps.releaseMining(mining)
        else
            mining.destroy()
    }

    readonly property Connections released: Connections {
        target: lookupSteps.popupModel

        function onStepsReleased(steps) {
            for (const step of steps)
                lookupSteps.release(step)
        }
    }
}
