// SPDX-License-Identifier: GPL-3.0-or-later
//
// Words to Learn First for one video or book (JitenWordsViewModel): a sheet over
// its library page. A word opens the lookup card over the sheet, where it can be
// mined. A click beside the sheet or Escape closes the card first, then goes
// back from a search to the work shown before, then closes the sheet.

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import Niratan
import NiratanStyle

Dialog {
    id: panel

    property string itemTitle
    // The source a mined card names: the video or book, and the book's cover.
    property string miningTitle
    property string miningCover
    // The word last clicked, when the dictionaries do not have it.
    property string unknownWord

    signal settingsRequested()

    function showVideo(path: string, title: string, miningTitle: string): void {
        panel.miningTitle = miningTitle
        panel.miningCover = ""
        words.open(path)
        panel.show(title)
    }

    // `source` is LibraryViewModel's miningSource().
    function showBook(title: string, source: var): void {
        panel.miningTitle = source.title ?? ""
        panel.miningCover = source.coverPath ?? ""
        words.openBook(title)
        panel.show(title)
    }

    function show(title: string): void {
        panel.itemTitle = title
        panel.unknownWord = ""
        // The field's clear button replaced the binding with an empty text.
        search.text = Qt.binding(() => words.query)
        panel.open()
    }

    function closeTop(): void {
        if (card.open)
            card.close()
        else if (words.canCancel)
            words.cancelSearch()
        else
            panel.close()
    }

    objectName: "jitenWordsPanel"
    title: qsTr("Words to Learn First")
    parent: Overlay.overlay
    // The dialog covers the window and draws the sheet itself, so that the
    // lookup card can reach beyond the sheet and still take input.
    width: parent?.width ?? 0
    height: parent?.height ?? 0
    padding: 0
    modal: true
    focus: true
    closePolicy: Popup.NoAutoClose
    background: null
    header: null
    footer: null

    onAboutToHide: card.close()
    onClosed: words.close()

    // One of the sheet's contents, fading as they replace each other.
    component Layer: PanelScaffold {
        property bool shown: false

        anchors.fill: parent
        enabled: shown
        opacity: shown ? 1 : 0
        visible: opacity > 0

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.motionNormal
                easing.type: Theme.easingStandard
            }
        }
    }

    JitenWordsViewModel {
        id: words

        objectName: "jitenWordsModel"
    }

    contentItem: FocusScope {
        focus: true
        Keys.onEscapePressed: panel.closeTop()

        InputShield {
            onClicked: panel.closeTop()
        }

        Item {
            id: sheet

            anchors.centerIn: parent
            width: Math.min(Theme.dialogWidth, panel.width - 2 * Theme.spacingLg)
            height: Math.min(Theme.wordsSheetHeight, panel.height - 2 * Theme.spacingLg)

            FloatingBackground {
                anchors.fill: parent
                radius: Theme.dialogRadius
                color: Theme.windowBackground
            }

            InputShield {
                onClicked: card.close()
            }

            PanelHeader {
                id: header

                title: panel.title
                subtitle: panel.itemTitle
                onCloseRequested: panel.close()
            }

            RoundedBody {
                id: body

                anchors.top: header.bottom
                anchors.bottom: parent.bottom
                anchors.bottomMargin: clipInset
                radius: Theme.dialogRadius
                contentInset: Theme.formPaddingHorizontal
                anchors.left: parent.left
                anchors.right: parent.right

                ListStatus {
                    visible: words.state === "loading"
                    busy: true
                }

                Column {
                    anchors.centerIn: parent
                    width: parent.width
                    spacing: Theme.spacingLg
                    visible: words.state === "needsKey" || words.state === "failed"

                    StyledLabel {
                        objectName: "wordsMessage"
                        x: Theme.formPaddingHorizontal
                        width: parent.width - 2 * x
                        text: words.message.length > 0 ? words.message
                            : qsTr("Connect your Jiten account in Settings to see how much of this you know.")
                        secondary: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                    }

                    Row {
                        anchors.horizontalCenter: parent.horizontalCenter
                        spacing: Theme.spacingSm

                        FormButton {
                            objectName: "wordsFailedChangeTitle"
                            visible: words.state === "failed"
                            text: words.canCancel ? qsTr("Cancel") : qsTr("Change Title")
                            onClicked: words.canCancel ? words.cancelSearch() : words.search(words.query)
                        }

                        FormButton {
                            objectName: "wordsActionButton"
                            prominent: true
                            text: words.state === "needsKey" ? qsTr("Open Settings") : qsTr("Try Again")
                            onClicked: {
                                if (words.state === "needsKey") {
                                    panel.close()
                                    panel.settingsRequested()
                                } else {
                                    words.retry()
                                }
                            }
                        }
                    }
                }

                Layer {
                    objectName: "wordsChooser"
                    shown: words.state === "choosing"

                    Item {
                        implicitHeight: search.implicitHeight

                        SearchBar {
                            id: search

                            anchors.left: parent.left
                            anchors.right: cancel.visible ? cancel.left : parent.right
                            anchors.rightMargin: cancel.visible ? Theme.spacingSm : 0
                            height: implicitHeight
                            inToolbar: true
                            fieldObjectName: "wordsSearchField"
                            text: words.query
                            placeholderText: qsTr("Title on Jiten")
                            onSubmitted: words.search(search.text)
                        }

                        FormButton {
                            id: cancel

                            objectName: "wordsCancelSearch"
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            visible: words.canCancel
                            text: qsTr("Cancel")
                            onClicked: words.cancelSearch()
                        }
                    }

                    FormSection {
                        visible: words.candidates.length > 0
                        title: qsTr("Titles")

                        Repeater {
                            model: words.candidates

                            delegate: Column {
                                id: candidate

                                required property int index
                                required property var modelData

                                width: parent.width

                                FormDivider { visible: candidate.index > 0 }
                                FormRow {
                                    objectName: "wordsCandidate"
                                    label: candidate.modelData.title
                                    subtitle: candidate.modelData.detail
                                    clickable: true
                                    onTapped: words.chooseTitle(candidate.index)
                                }
                            }
                        }
                    }

                    StyledLabel {
                        visible: words.candidates.length === 0
                        width: parent.width
                        text: words.query.length > 0
                            ? (words.book ? qsTr("Jiten has no book by this title. Try a shorter one.")
                                          : qsTr("Jiten has no anime, drama or film by this title. Try its Japanese title."))
                            : qsTr("The file's name does not say what this is. Search for its title.")
                        secondary: true
                        wrapMode: Text.WordWrap
                        horizontalAlignment: Text.AlignHCenter
                    }
                }

                Layer {
                    objectName: "wordsResult"
                    shown: words.state === "ready"

                    FormSection {
                        // The kind comes first, as a long title is cut off at its end.
                        title: [words.kind, words.title].filter(part => part.length > 0).join(" · ")

                        headerAccessory: [
                            LinkButton {
                                objectName: "wordsChangeTitle"
                                small: true
                                text: qsTr("Change")
                                onClicked: words.search(words.query)
                            },
                            LinkButton {
                                objectName: "wordsRefresh"
                                small: true
                                text: words.updating ? qsTr("Refreshing…") : qsTr("Refresh")
                                enabled: !words.updating
                                onClicked: words.refresh()
                            }
                        ]
                        footer: words.savedOn.length > 0
                                ? qsTr("Jiten could not be reached. These figures are from %1.").arg(words.savedOn) : ""

                        FormPickerRow {
                            visible: words.episodes.length > 0
                            controlName: "wordsEpisode"
                            label: words.book ? qsTr("Volume") : qsTr("Episode")
                            subtitle: words.missingEpisode >= 0
                                ? (words.book ? qsTr("Volume %1 is not on Jiten under this title.")
                                              : qsTr("Episode %1 is not on Jiten under this title."))
                                    .arg(words.missingEpisode) : ""
                            largeList: true
                            model: words.episodes
                            currentIndex: words.episodeIndex
                            onActivated: index => words.chooseEpisode(index)
                        }

                        FormDivider { visible: words.episodes.length > 0 }
                        FormRow {
                            label: qsTr("Words Known or Learning")

                            StyledLabel {
                                objectName: "wordsCoverage"
                                anchors.verticalCenter: parent.verticalCenter
                                text: words.coverage < 0 ? "–" : words.coverage + "%"
                                weight: Theme.weightSemibold
                                monospacedDigits: true
                            }
                        }

                        FormDivider {}
                        FormRow {
                            label: qsTr("Difficulty")

                            StyledLabel {
                                anchors.verticalCenter: parent.verticalCenter
                                text: words.difficulty
                                weight: Theme.weightSemibold
                            }
                        }
                    }

                    FormSection {
                        title: qsTr("Learn These First")
                        footer: qsTr("See every word on <a href=\"%1\">Jiten</a>. Data from Jiten, CC BY-SA 4.0.")
                            .arg(words.pageUrl)

                        Repeater {
                            model: words.words

                            delegate: Column {
                                id: word

                                required property int index
                                required property var modelData

                                width: parent.width

                                FormDivider { visible: word.index > 0 }
                                FormRow {
                                    id: wordRow

                                    objectName: "wordRow"
                                    label: word.modelData.text
                                    subtitle: [word.modelData.reading, word.modelData.meaning]
                                        .filter(part => part.length > 0).join("  ·  ")
                                    clickable: true
                                    onTapped: {
                                        const origin = wordRow.mapToItem(card, 0, 0)
                                        card.lookup(word.modelData.text, "",
                                                    Qt.rect(origin.x, origin.y, wordRow.width, wordRow.height))
                                        panel.unknownWord = card.open ? "" : word.modelData.text
                                    }

                                    StyledLabel {
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: qsTr("%1×").arg(word.modelData.occurrences)
                                        textStyle: Theme.calloutFont
                                        secondary: true
                                        monospacedDigits: true
                                    }
                                }

                                FormRow {
                                    objectName: "wordWithoutEntry"
                                    visible: panel.unknownWord === word.modelData.text
                                    glyph: "exclamationmark.triangle"
                                    label: qsTr("Your dictionaries have no entry for %1.").arg(word.modelData.text)
                                }
                            }
                        }

                        FormRow {
                            visible: words.words.length === 0 && words.updating
                            label: qsTr("Finding words…")

                            BusyIndicator {
                                anchors.verticalCenter: parent.verticalCenter
                            }
                        }

                        FormRow {
                            visible: words.words.length === 0 && !words.updating
                            label: qsTr("Nothing new here: you know the words this uses.")
                        }
                    }
                }
            }
        }

        HostedLookupCard {
            id: card

            anchors.fill: parent
            cardObjectName: "wordsLookupCard"
            wholeQuery: true
            documentTitle: panel.miningTitle
            coverPath: panel.miningCover
            onDismissRequested: card.close()
        }

        AnkiMiningToast {
            status: card.toastMining.toastStatus
            message: card.toastMining.toastMessage
        }
    }
}
