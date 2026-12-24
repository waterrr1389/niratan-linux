// SPDX-License-Identifier: GPL-3.0-or-later
//
// Each entry holds the mode key the view model takes, its title and its SF
// Symbol, in display order. Missing belongs to the library modes but is kept
// apart: the sidebar shows it only while it has items or is selected, and the
// title menu lists it after the other library modes. The application has no
// way to fill a mode with `needs`; it shows what an older library holds. `needs`
// is the mode whose count tells whether there is any.

.pragma library

var libraryModes = [
    { mode: "continueWatching", title: qsTr("Continue Watching"), symbol: "play.circle" },
    { mode: "recent", title: qsTr("Recent"), symbol: "clock" },
    { mode: "all", title: qsTr("All Videos"), symbol: "film.stack" },
    { mode: "unwatched", title: qsTr("Unwatched"), symbol: "circle.dashed" },
    { mode: "finished", title: qsTr("Finished"), symbol: "checkmark.circle" },
    { mode: "favorites", title: qsTr("Favorites"), symbol: "star", needs: "favorites" }
]

var missingMode = { mode: "missing", title: qsTr("Missing"), symbol: "exclamationmark.triangle" }

var organizationModes = [
    { mode: "series", title: qsTr("Series"), symbol: "rectangle.stack" },
    { mode: "folders", title: qsTr("Folders"), symbol: "folder" },
    { mode: "collections", title: qsTr("Collections"), symbol: "square.stack",
      needs: "collections" },
    { mode: "needsReview", title: qsTr("Needs Review"), symbol: "tray", needs: "collections" }
]

// Whether the lists offer the mode: one with `needs` while there is any of it
// or it is the current mode.
function isOffered(entry, counts, current) {
    return !entry.needs || (counts[entry.needs] ?? 0) > 0 || entry.mode === current
}

function offered(modes, counts, current) {
    return modes.filter(entry => isOffered(entry, counts, current))
}

// The entry for a mode key, or undefined for an unknown key.
function entry(mode) {
    return libraryModes.concat([missingMode], organizationModes)
        .find(candidate => candidate.mode === mode)
}
