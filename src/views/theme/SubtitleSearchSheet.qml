// SPDX-License-Identifier: GPL-3.0-or-later
//
// Local verification sheet for Find Subtitles Online and the settings of an
// API key, shown with NIRATAN_THEME_PREVIEW=subtitles: every state beside the
// others with demo values. Nothing is asked of any site.
import QtQuick
import Niratan
import NiratanStyle

Rectangle {
    id: sheet

    color: Theme.windowBackground

    component DemoSearch: DemoSubtitleTitle {
        property bool hasSeasons: false
        property int season: 1
        property int episode: 5
        property bool movie: false
        property bool showAll: false
        property string pack
        property var files: []
        property string notice
        property int downloadingRow: -1
        property string downloadError

        function setSeason(season: int): void {}
        function setEpisode(episode: int): void {}
        function setShowAll(all: bool): void { showAll = all }
        function leavePack(): void {}
        function download(row: int): void {}
    }

    component DemoAccount: QtObject {
        property bool connected: false
        property bool busy: false
        property string error

        signal changed()

        function refresh(): void {}
        function connectAccount(key: string): void {}
        function disconnectAccount(): void {}
    }

    component Panel: Item {
        id: panel

        required property DemoSearch search

        width: Theme.dialogWidth
        height: Theme.modalSheetHeight

        FloatingBackground {
            anchors.fill: parent
            radius: Theme.dialogRadius
            color: Theme.windowBackground
        }

        PanelHeader {
            id: header

            title: "Find Subtitles Online"
            subtitle: "[Group] Shirokuma Cafe - 05 [1080p]"
        }

        RoundedBody {
            anchors.fill: parent
            anchors.topMargin: header.height
            anchors.bottomMargin: clipInset
            radius: Theme.dialogRadius
            contentInset: Theme.formPaddingHorizontal

            SubtitleSearchContent {
                anchors.fill: parent
                search: panel.search
            }
        }
    }

    Flow {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 20

        Panel {
            search: DemoSearch { state: "needsKey" }
        }
        Panel {
            search: DemoSearch {
                state: "choosing"
                candidates: [
                    { title: "Shirokuma Cafe", detail: "Anime · しろくまカフェ · Polar Bear Cafe" },
                    { title: "Shirokuma Cafe 2nd Season Special Collection of Everything", detail: "Film" }
                ]
            }
        }
        Panel {
            search: DemoSearch {
                state: "choosing"
                query: "Unknown Title"
                canCancel: true
            }
        }
        Panel {
            search: DemoSearch {
                files: [
                    { name: "Shirokuma Cafe - 05.ja.srt", detail: "Best match · Japanese · 24 KB", kind: "file", suggested: true },
                    { name: "[A-Very-Long-Group-Name&Another-One]_Shirokuma_Cafe_-_05_(WEBRip_1920x1080_HEVC_10bit_AAC)_[JPN][0123ABCD].ass", detail: "Japanese · 180 KB", kind: "file", suggested: false },
                    { name: "しろくまカフェ.S01E05.ペンギンさんの本気とパンダくんのアルバイトとラマさんのお花見.WEBRip.Netflix.ja[cc].srt", detail: "Japanese · 31 KB", kind: "file", suggested: false },
                    { name: "Shirokuma Cafe - 05.srt", detail: "Language not stated · 22 KB", kind: "file", suggested: false },
                    { name: "Shirokuma Cafe (01-50).zip", detail: "Pack · Episodes 1–50 · 1 MB", kind: "pack", suggested: false },
                    { name: "Shirokuma Cafe BD.7z", detail: "Cannot be opened here · 2 MB", kind: "closedPack", suggested: false }
                ]
            }
        }
        Panel {
            search: DemoSearch {
                notice: "No file is numbered as episode 5. Show all files to see how they are numbered."
                downloadError: "This subtitle runs far beyond the end of the video, so it belongs to something else."
                downloadingRow: 0
                files: [
                    { name: "Shirokuma Cafe (01-50).zip", detail: "Pack · Episodes 1–50 · 1 MB", kind: "pack", suggested: false }
                ]
            }
        }
        Panel {
            search: DemoSearch {
                siteIndex: 1
                title: "Breaking Bad (2008)"
                hasSeasons: true
                season: 5
                episode: 14
                files: [
                    { name: "Breaking.Bad.S05E14.1080p.BluRay.x264-DEMAND.srt", detail: "Best match · English · 38 KB", kind: "file", suggested: true },
                    { name: "Breaking.Bad.S05E14.Ozymandias.srt", detail: "English · From Breaking.Bad.S05.1080p.BluRay.x264-DEMAND", kind: "file", suggested: false },
                    { name: "Breaking.Bad.S05E14.720p.WEB-DL.SDH.srt", detail: "English · For the hard of hearing · 44 KB", kind: "file", suggested: false },
                    { name: "Breaking.Bad.S05E14.Forced.srt", detail: "English · Only some lines · 1 KB", kind: "file", suggested: false }
                ]
            }
        }
        Panel {
            search: DemoSearch {
                state: "failed"
                message: "Jimaku could not be reached."
            }
        }

        Column {
            width: Theme.formMaxContentWidth
            spacing: 20

            ApiKeySection {
                account: DemoAccount {}
                namePrefix: "demo"
                connectHint: "Where to make a key."
            }
            ApiKeySection {
                account: DemoAccount { error: "Jimaku did not accept the API key." }
                namePrefix: "demo"
                connectHint: "Where to make a key."
            }
            ApiKeySection {
                account: DemoAccount { connected: true }
                namePrefix: "demo"
                connectedHint: "What it is for."
                connectedDetail: "47 downloads left today"
            }
        }
    }
}
