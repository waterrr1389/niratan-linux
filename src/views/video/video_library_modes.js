// SPDX-License-Identifier: GPL-3.0-or-later
//
// The video library's display modes, following
// Features/Video/VideoLibraryView.swift `VideoLibraryDisplayMode.libraryModes`,
// `.organizationModes`, `.sidebarSystemImage` and `.titleKey`. Each entry
// holds the mode key the view model takes, its title and its SF Symbol, in
// Swift's order. Missing belongs to the library modes but is kept apart:
// the sidebar shows it only while it has items or is selected, and the title
// menu lists it after the other library modes.

.pragma library

var libraryModes = [
    { mode: "continueWatching", title: qsTr("Continue Watching"), symbol: "play.circle" },
    { mode: "recent", title: qsTr("Recent"), symbol: "clock" },
    { mode: "all", title: qsTr("All Videos"), symbol: "film.stack" },
    { mode: "unwatched", title: qsTr("Unwatched"), symbol: "circle.dashed" },
    { mode: "finished", title: qsTr("Finished"), symbol: "checkmark.circle" },
    { mode: "favorites", title: qsTr("Favorites"), symbol: "star" }
]

var missingMode = { mode: "missing", title: qsTr("Missing"), symbol: "exclamationmark.triangle" }

var organizationModes = [
    { mode: "series", title: qsTr("Series"), symbol: "rectangle.stack" },
    { mode: "folders", title: qsTr("Folders"), symbol: "folder" },
    { mode: "collections", title: qsTr("Collections"), symbol: "square.stack" },
    { mode: "needsReview", title: qsTr("Needs Review"), symbol: "tray" }
]

// The entry for a mode key, or undefined for an unknown key.
function entry(mode) {
    return libraryModes.concat([missingMode], organizationModes)
        .find(candidate => candidate.mode === mode)
}
