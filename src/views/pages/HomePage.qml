// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Home section: a dashboard of what the user is in the middle of, in the
// application's look.
//
// The page draws its own toolbar row, the title "Home" as the other sections
// title their columns, with no search field and no actions. Below it the cards
// fill the width in two rows: Continue reading, Continue watching and Today,
// then Past week and Recently added, each row sharing its width by the cards'
// weights. A narrower detail gives Continue reading a row of its own, and a
// narrow one gives every card its own. Each row is as tall as its tallest
// card; the Past week row takes the height the content leaves, its chart
// growing into it, and the page scrolls when the rows need more. Continue
// watching and Recently added are left out while they have nothing to show.
//
// Data comes from HomeViewModel, which reads the page's
// VideoLibraryViewModel for Continue watching. Opening uses the commands the
// Bookshelf and the video library use: LibraryViewModel.openBook (forwarded
// as bookOpened) and video_open.js (videoOpened). Today and Past week ask the
// window for Statistics; Today's off state asks it for Settings. The page
// refreshes when it is created (the window recreates it on each visit), when
// the reader closes and when the player window closes.
//
// Motion: the cards enter staggered in reading order when the page is
// created, never on a refresh or a resize; cards and entries that open
// something lift and sink as the shelf's books do (HomeCard, HomePressable).
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import Niratan
import "../video/video_open.js" as VideoOpen

Item {
    id: page

    signal bookOpened(string folder)
    signal videoOpened(url videoUrl, url subtitleUrl, bool fromBeginning)
    signal statisticsRequested()
    signal settingsRequested()

    // Room the window asks for at the toolbar row's leading edge, where its
    // sidebar toggle floats while the sidebar is collapsed.
    property real toolbarInset: 0
    // Room the window asks for at the toolbar row's trailing end, where its
    // window buttons sit.
    property real toolbarTrailingInset: 0
    readonly property int toolbarHeight: Theme.sourceListToolbarHeight
    // Raised by the window each time the reader closes.
    property int readerCloses: 0
    // Set by the shell; Continue watching follows its close.
    property var playerWindow

    onReaderClosesChanged: home.refresh()

    LibraryViewModel {
        id: library

        onBookOpened: folder => page.bookOpened(folder)
        onBooksChanged: home.refresh()
    }

    VideoLibraryViewModel {
        id: video

        objectName: "homeVideoLibraryModel"
    }

    HomeViewModel {
        id: home

        objectName: "homeModel"
        videoLibrary: video
    }

    BookAccessRecorder {
        model: library
    }

    // As the video library page: no thumbnail generation while the Video
    // window has a session open, and Continue watching re-read when it closes.
    VideoPlayerWatch {
        model: video
        playerWindow: page.playerWindow
        onVideoClosed: home.refresh()
    }

    FileDialog {
        id: importDialog

        title: qsTr("Import EPUB")
        nameFilters: [qsTr("EPUB books (*.epub)")]
        fileMode: FileDialog.OpenFiles
        onAccepted: library.importBooks(selectedFiles)
    }

    LibraryErrorAlert {
        model: library
    }

    // The toolbar row.
    Item {
        id: toolbar

        width: parent.width
        height: page.toolbarHeight

        SourceListTitle {
            text: qsTr("Home")
            leadingInset: page.toolbarInset
        }
    }

    Flickable {
        id: flick

        objectName: "homeScroll"
        anchors.top: toolbar.bottom
        anchors.bottom: parent.bottom
        width: parent.width
        clip: true
        contentWidth: width
        contentHeight: content.height
        boundsBehavior: Flickable.StopAtBounds

        ScrollBar.vertical: ScrollBar {}

        // Each card's row and horizontal place, from the width alone, so the
        // cards' heights (which follow their widths) feed only the rows.
        readonly property real innerWidth: flick.width - 2 * Theme.formPaddingHorizontal
        readonly property var cardRows: {
            const cards = [readingCard, watchingCard, todayCard, weekCard, recentCard]
                .filter(card => card.shown)
            const shown = card => cards.indexOf(card) >= 0
            const pick = row => row.filter(shown)
            let rows
            if (page.width >= Theme.homeWideWidth)
                rows = [pick([readingCard, watchingCard, todayCard]), pick([weekCard, recentCard])]
            else if (page.width >= Theme.homeMediumWidth)
                rows = [[readingCard], pick([watchingCard, todayCard]), pick([weekCard, recentCard])]
            else
                rows = cards.map(card => [card])
            return rows.filter(row => row.length > 0)
        }
        readonly property var columnBoxes: {
            const boxes = {}
            flick.cardRows.forEach((row, rowIndex) => {
                const weights = row.reduce((sum, card) => sum + card.weight, 0)
                const room = flick.innerWidth - (row.length - 1) * Theme.dashboardCardSpacing
                let x = Theme.formPaddingHorizontal
                for (const card of row) {
                    const width = room * card.weight / weights
                    boxes[card.objectName] = { row: rowIndex, x: x, width: width }
                    x += width + Theme.dashboardCardSpacing
                }
            })
            return boxes
        }
        // Each row's top and height: its tallest card's, and the Past week
        // row also takes what the viewport leaves.
        readonly property var rowBoxes: {
            const natural = flick.cardRows.map(
                row => row.reduce((tallest, card) => Math.max(tallest, card.implicitHeight), 0))
            const spacing = Math.max(0, natural.length - 1) * Theme.dashboardCardSpacing
            const used = natural.reduce((sum, height) => sum + height, 0) + spacing
            const room = flick.height - 2 * Theme.formPaddingVertical
            const extra = Math.max(0, room - used)
            const weekRow = flick.cardRows.findIndex(row => row.indexOf(weekCard) >= 0)
            let y = Theme.formPaddingVertical
            return natural.map((height, index) => {
                const box = { y: y, height: height + (index === weekRow ? extra : 0) }
                y += box.height + Theme.dashboardCardSpacing
                return box
            })
        }

        Item {
            id: content

            width: flick.width
            height: flick.rowBoxes.reduce((sum, box) => sum + box.height, 0)
                    + Math.max(0, flick.rowBoxes.length - 1) * Theme.dashboardCardSpacing
                    + 2 * Theme.formPaddingVertical

            HomeContinueReadingCard {
                id: readingCard

                readonly property bool shown: true
                readonly property real weight: Theme.homeReadingWeight

                objectName: "homeContinueReadingCard"
                layout: flick
                book: home.continueReading
                onOpenRequested: folder => library.openBook(folder)
                onImportRequested: importDialog.open()
            }

            HomeContinueWatchingCard {
                id: watchingCard

                readonly property bool shown: home.continueWatching.length > 0
                readonly property real weight: Theme.homeWatchingWeight

                objectName: "homeContinueWatchingCard"
                layout: flick
                rows: home.continueWatching
                library: video
                onOpenRequested: row => {
                    const opened = VideoOpen.openItem(video, row, false)
                    if (opened)
                        page.videoOpened(opened.url, opened.subtitleUrl, opened.fromBeginning)
                }
            }

            HomeTodayCard {
                id: todayCard

                readonly property bool shown: true
                readonly property real weight: Theme.homeTodayWeight

                objectName: "homeTodayCard"
                layout: flick
                statisticsEnabled: home.statisticsEnabled
                today: home.today
                minedCards: home.todayMinedCards
                onClicked: page.statisticsRequested()
                onSettingsRequested: page.settingsRequested()
            }

            HomeWeekCard {
                id: weekCard

                readonly property bool shown: true
                readonly property real weight: Theme.homeWeekWeight

                objectName: "homeWeekCard"
                layout: flick
                days: home.pastWeek
                onClicked: page.statisticsRequested()
            }

            HomeRecentlyAddedCard {
                id: recentCard

                readonly property bool shown: home.recentlyAdded.length > 0
                readonly property real weight: Theme.homeRecentWeight

                objectName: "homeRecentlyAddedCard"
                layout: flick
                books: home.recentlyAdded
                onOpenRequested: folder => library.openBook(folder)
            }
        }
    }

    // The entrance plays once, when the page is created.
    Component.onCompleted: {
        let order = 0
        for (const row of flick.cardRows) {
            for (const card of row)
                card.enter(order++)
        }
    }
}
