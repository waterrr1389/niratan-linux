// SPDX-License-Identifier: GPL-3.0-or-later
//
// Continue reading: the book read most recently and still in progress
// (HomeViewModel.continueReading), its cover, title, chapter and the time
// since it was last read, and its progress as the shelf shows it. A click on
// the card opens the book. Without such a book the card says so and offers
// the shelf's Import EPUB.
import QtQuick
import QtQuick.Layouts
import Niratan

HomeCard {
    id: card

    // HomeViewModel.continueReading; empty when no book is in progress.
    property var book: ({})
    readonly property bool hasBook: (card.book.folder ?? "").length > 0

    signal openRequested(string folder)
    signal importRequested()

    interactive: card.hasBook
    onClicked: card.openRequested(card.book.folder)

    RowLayout {
        Layout.fillWidth: true
        visible: card.hasBook
        spacing: Theme.spacingLg

        HomeCover {
            Layout.preferredWidth: Theme.homeReadingCoverWidth
            Layout.preferredHeight: implicitHeight
            Layout.alignment: Qt.AlignTop
            source: card.book.cover ?? ""
            surroundColor: card.surfaceColor
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.spacingXs

            HomeCaption {
                Layout.fillWidth: true
                symbol: "clock"
                text: card.book.lastReadText ?? ""
            }

            StyledLabel {
                Layout.fillWidth: true
                Layout.topMargin: Theme.spacingXs
                text: card.book.title ?? ""
                textStyle: Theme.title3Font
                weight: Theme.weightSemibold
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }

            StyledLabel {
                Layout.fillWidth: true
                visible: text.length > 0
                text: card.book.chapterTitle ?? ""
                textStyle: Theme.calloutFont
                secondary: true
                elide: Text.ElideRight
            }

            Item {
                Layout.fillHeight: true
                Layout.minimumHeight: Theme.spacingSm
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingSm

                ProgressTrack {
                    Layout.fillWidth: true
                    value: card.book.progress ?? 0
                }

                StyledLabel {
                    text: (card.book.percent ?? "") + "%"
                    textStyle: Theme.captionFont
                    secondary: true
                    monospacedDigits: true
                }
            }
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        visible: !card.hasBook
        spacing: Theme.spacingMd

        HomeCaption {
            Layout.fillWidth: true
            symbol: "book"
            text: qsTr("Continue Reading")
        }

        StyledLabel {
            Layout.fillWidth: true
            text: qsTr("No book in progress")
            textStyle: Theme.bodyFont
            secondary: true
            wrapMode: Text.Wrap
        }

        FormButton {
            text: qsTr("Import EPUB")
            glyph: "plus"
            onClicked: card.importRequested()
        }
    }
}
