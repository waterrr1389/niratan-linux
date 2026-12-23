// SPDX-License-Identifier: GPL-3.0-or-later
//
// Finding a title on Jimaku (JimakuTitleViewModel): its search, the titles
// found, and what to do when there is no key or no answer. A message left
// after saving, in the state "saved", is shown here too.

import QtQuick
import Niratan

Item {
    id: titleSearch

    // A JimakuTitleViewModel, or a stand-in with its properties.
    required property var search

    signal settingsRequested()
    signal closeRequested()

    function reset(): void {
        chooser.resetField()
    }

    Connections {
        target: titleSearch.search

        // Nothing but typing a title leads on from here.
        function onChanged() {
            if (titleSearch.search.state === "choosing" && titleSearch.search.candidates.length === 0)
                chooser.focusField()
        }
    }

    ListStatus {
        visible: titleSearch.search.state === "loading"
        busy: true
    }

    SheetMessage {
        visible: titleSearch.search.state === "needsKey" || titleSearch.search.state === "failed"
                 || titleSearch.search.state === "saved"
        messageName: "subtitleSearchMessage"
        text: titleSearch.search.message.length > 0 ? titleSearch.search.message
            : qsTr("Connect your free Jimaku account in Settings to find Japanese subtitles.")

        FormButton {
            objectName: "subtitleSearchChangeTitle"
            visible: titleSearch.search.state === "failed"
            text: titleSearch.search.canCancel ? qsTr("Cancel") : qsTr("Change Title")
            onClicked: titleSearch.search.canCancel ? titleSearch.search.cancelSearch()
                                                : titleSearch.search.search(titleSearch.search.query)
        }

        FormButton {
            objectName: "subtitleSearchAction"
            prominent: true
            text: titleSearch.search.state === "needsKey" ? qsTr("Open Settings")
                : titleSearch.search.state === "saved" ? qsTr("Done") : qsTr("Try Again")
            onClicked: {
                if (titleSearch.search.state === "needsKey")
                    titleSearch.settingsRequested()
                else if (titleSearch.search.state === "saved")
                    titleSearch.closeRequested()
                else
                    titleSearch.search.retry()
            }
        }
    }

    TitleChooser {
        id: chooser

        objectName: "subtitleSearchChooser"
        namePrefix: "subtitleSearch"
        shown: titleSearch.search.state === "choosing"
        query: titleSearch.search.query
        candidates: titleSearch.search.candidates
        canCancel: titleSearch.search.canCancel
        placeholderText: qsTr("Title on Jimaku")
        emptyText: titleSearch.search.query.length > 0
            ? qsTr("Jimaku has nothing by this title. Try its Japanese title or a shorter one.")
            : qsTr("The file's name does not say what this is. Search for its title.")
        onSearched: text => titleSearch.search.search(text)
        onCanceled: titleSearch.search.cancelSearch()
        onChosen: index => titleSearch.search.chooseEntry(index)
    }
}
