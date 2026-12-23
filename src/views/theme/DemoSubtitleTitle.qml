// SPDX-License-Identifier: GPL-3.0-or-later
//
// A stand-in for SubtitleTitleViewModel with demo values, for the verification
// sheets.
import QtQuick

QtObject {
    property string state: "files"
    property string message
    property string query: "Shirokuma Cafe"
    property var candidates: []
    property bool canCancel: false
    property string title: "Shirokuma Cafe"
    property string pageUrl: "https://jimaku.cc"
    property var sites: ["Jimaku (Japanese)", "SubDL (English)"]
    property int siteIndex: 0
    property string siteName: siteIndex === 0 ? "Jimaku" : "SubDL"
    property string keyHint: "Connect your free " + siteName + " account in Settings to find " + (siteIndex === 0 ? "Japanese" : "English") + " subtitles."
    property string chooserHint: siteName + " has nothing by this title. Try its Japanese title or a shorter one."

    signal changed()

    function chooseSite(index: int): void { siteIndex = index }
    function retry(): void {}
    function search(text: string): void {}
    function cancelSearch(): void {}
    function chooseEntry(index: int): void {}
}
