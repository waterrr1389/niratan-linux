// SPDX-License-Identifier: GPL-3.0-or-later
//
// Local verification sheet for the reader's lookup surface and the mining
// toast, shown with NIRATAN_THEME_PREVIEW=lookup. The lookup uses the installed
// dictionaries; nothing is wired to the reader or to Anki.
//
// A click on a stand-in selection closes a shown card; while it is hidden or
// closing, the click looks up the other of two words, so a click during a close
// shows the new lookup entering. The upper selection opens the card beside it,
// as vertical text does, the lower one above it, as horizontal text does.
//
// A click on the right half cycles the upper toast through hidden, pending and
// added.
import QtQuick
import Niratan

Rectangle {
    id: sheet

    color: Theme.windowBackground

    // The two words the stand-in selections look up in turn.
    property bool nextIsDrink: false
    property Item anchorItem: upperSelection
    property string upperToastStatus: "added"
    property string lowerToastStatus: "failed"

    function cycleUpperToast(): void {
        sheet.upperToastStatus = sheet.upperToastStatus === "" ? "pending"
            : sheet.upperToastStatus === "pending" ? "added" : ""
    }

    function lookUpFrom(selection: Item): void {
        if (surface.shown) {
            popup.clear()
            return
        }
        sheet.anchorItem = selection
        popup.lookup(sheet.nextIsDrink ? "飲む" : "食べる")
        sheet.nextIsDrink = !sheet.nextIsDrink
    }

    component StandInSelection: Rectangle {
        id: standIn

        width: Theme.lookupControlWidth
        height: Theme.lookupControlHeight
        color: Qt.alpha(Theme.accent, 0.3)

        signal tapped()

        TapHandler {
            onTapped: standIn.tapped()
        }
    }

    // The left half: a stand-in page with the selections the popup anchors to.
    Item {
        id: stage

        width: parent.width / 2
        height: parent.height

        StandInSelection {
            id: upperSelection

            x: (parent.width - width) / 2
            y: parent.height / 3
            onTapped: sheet.lookUpFrom(upperSelection)
        }

        StandInSelection {
            id: lowerSelection

            x: (parent.width - width) / 2
            y: parent.height - height - Theme.spacingXl
            onTapped: sheet.lookUpFrom(lowerSelection)
        }

        ReaderLookupSurface {
            id: surface

            popupModel: popup
            miningModel: mining
            player: sasayaki
            selectionAnchor: Qt.rect(sheet.anchorItem.x, sheet.anchorItem.y,
                                     sheet.anchorItem.width, sheet.anchorItem.height)
            shown: popup.hasResults
            // The lower selection is horizontal text, so its card sits above.
            vertical: sheet.anchorItem === lowerSelection ? false : ReaderViewModel.verticalWriting
        }
    }

    TapHandler {
        target: null
        onTapped: point => {
            if (point.position.x >= sheet.width / 2)
                sheet.cycleUpperToast()
        }
    }

    Item {
        x: parent.width / 2
        width: parent.width / 2
        height: parent.height / 2

        AnkiMiningToast {
            status: sheet.upperToastStatus
            message: "食べる"
        }
    }

    Item {
        x: parent.width / 2
        y: parent.height / 2
        width: parent.width / 2
        height: parent.height / 2

        AnkiMiningToast {
            status: sheet.lowerToastStatus
            message: qsTr("AnkiConnect is not reachable.")
        }
    }

    DictionaryPopupModel {
        id: popup

        dark: Theme.dark
        background: Theme.popupBackground
        textColor: Theme.popupText
        onHtmlChanged: {
            if (hasResults)
                surface.showResults(html)
            else
                surface.clearResults()
        }
    }

    MiningViewModel {
        id: mining
    }

    SasayakiViewModel {
        id: sasayaki
    }

    Component.onCompleted: sheet.lookUpFrom(upperSelection)
}
