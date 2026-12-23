// SPDX-License-Identifier: GPL-3.0-or-later
//
// Local verification sheet for the subtitles of a season, shown with
// NIRATAN_THEME_PREVIEW=season: a long season, one with gaps, a running
// download and a finished one, with demo values. Nothing is asked of any site.
import QtQuick
import Niratan
import NiratanStyle

Rectangle {
    id: sheet

    color: Theme.windowBackground

    function row(episode: int, file: string, detail: string, ticked: bool, progress: string): var {
        return { video: "[Group] Shirokuma Cafe - " + String(episode).padStart(2, "0") + " [1080p]",
                 file: file, detail: detail, ticked: ticked, progress: progress }
    }

    function name(episode: int): string {
        return "Shirokuma.Cafe.S01E" + String(episode).padStart(2, "0") + ".WEBRip.Netflix.ja[cc].srt"
    }

    component DemoSeason: QtObject {
        property string state: "files"
        property string message
        property string query: "Shirokuma Cafe"
        property var candidates: []
        property bool canCancel: false
        property string title: "Shirokuma Cafe"
        property string pageUrl: "https://jimaku.cc"
        property var seasons: ["Shirokuma Cafe"]
        property int seasonIndex: 0
        property var list: []
        property ListModel rows: ListModel {}
        property var releases: ["webrip.netflix.ja[cc]", "[Group]", "Shirokuma Cafe (01-26).zip"]
        property int releaseIndex: 0
        property int tickedCount: list.filter(row => row.ticked).length
        property string activity
        property string notice
        property int doneCount: 0
        property int runCount: 0
        property string summary
        property int failedCount: 0

        signal changed()

        Component.onCompleted: list.forEach(row => rows.append(row))
        function search(text: string): void {}
        function cancelSearch(): void {}
        function chooseEntry(index: int): void {}
        function chooseSeason(index: int): void {}
        function chooseRelease(index: int): void {}
        function setTicked(row: int, ticked: bool): void {}
        function tickAll(ticked: bool): void {}
        function download(): void {}
        function cancel(): void {}
        function retryFailed(): void {}
        function planAgain(): void {}
        function retry(): void {}
    }

    component Panel: Item {
        id: panel

        required property DemoSeason season

        width: Theme.dialogWidth
        height: parent.height

        FloatingBackground {
            anchors.fill: parent
            radius: Theme.dialogRadius
            color: Theme.windowBackground
        }

        PanelHeader {
            id: header

            title: "Find Subtitles for a Season"
            subtitle: "Shirokuma Cafe"
        }

        RoundedBody {
            anchors.fill: parent
            anchors.topMargin: header.height
            anchors.bottomMargin: clipInset
            radius: Theme.dialogRadius
            contentInset: Theme.formPaddingHorizontal

            SeasonSubtitlesContent {
                anchors.fill: parent
                season: panel.season
            }
        }
    }

    Row {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 20

        Panel {
            season: DemoSeason {
                list: Array.from({ length: 26 }, (_, i) => sheet.row(i + 1, sheet.name(i + 1), "Japanese", true, ""))
            }
        }
        Panel {
            season: DemoSeason {
                seasons: ["Shirokuma Cafe", "Shirokuma Cafe 2"]
                activity: "Waiting for Jimaku…"
                notice: "Shirokuma Cafe BD.zip could not be opened."
                list: [
                    sheet.row(1, sheet.name(1), "Japanese · Already has [Group] Shirokuma Cafe - 01 [1080p].ja.srt", false, ""),
                    sheet.row(2, "[Another-Group] Shirokuma Cafe - 02 (BD 1920x1080 HEVC 10bit) [0123ABCD].ja.ass", "Japanese · From another release", true, ""),
                    sheet.row(3, "Shirokuma Cafe - 03.srt", "Language not stated · From another release", false, ""),
                    sheet.row(4, "", "No file for episode 4.", false, ""),
                    sheet.row(5, "", "Episode 5 is there only in other languages.", false, ""),
                    sheet.row(6, "Shirokuma Cafe - 32.ja.srt", "Japanese · Episode 32 · Jimaku takes it for this episode", false, ""),
                    { video: "Shirokuma Cafe Extra", file: "", detail: "The name does not say which episode this is.", ticked: false, progress: "" }
                ]
            }
        }
        Panel {
            season: DemoSeason {
                state: "running"
                doneCount: 3
                runCount: 26
                list: Array.from({ length: 26 }, (_, i) => sheet.row(i + 1, sheet.name(i + 1),
                    i < 3 ? "Saved as [Group] Shirokuma Cafe - 0" + (i + 1) + " [1080p].ja.srt"
                          : i === 3 ? "Downloading…" : "Waiting", true,
                    i < 3 ? "saved" : i === 3 ? "running" : "waiting"))
            }
        }
        Panel {
            season: DemoSeason {
                state: "finished"
                summary: "2 saved · 1 failed · 1 not downloaded"
                failedCount: 1
                list: [
                    sheet.row(1, sheet.name(1), "Saved as [Group] Shirokuma Cafe - 01 [1080p].ja.srt", true, "saved"),
                    sheet.row(2, sheet.name(2), "This file holds no subtitles that can be read.", true, "failed"),
                    sheet.row(3, sheet.name(3), "Saved as [Group] Shirokuma Cafe - 03 [1080p].ja.2.srt", true, "saved"),
                    sheet.row(4, sheet.name(4), "Not downloaded", true, "canceled"),
                    sheet.row(5, "", "No file for episode 5.", false, "")
                ]
            }
        }
    }
}
