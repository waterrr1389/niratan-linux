// SPDX-License-Identifier: GPL-3.0-or-later
//
// Opening a video library row: a row whose file disappeared leaves the view
// model's error behind and opens nothing.
.pragma library

// What the page emits as videoOpened(url, subtitleUrl, fromBeginning), or
// null when nothing opens.
function openItem(model, row, fromBeginning) {
    if (!row)
        return null
    model.select(row.id)
    var url = fromBeginning ? model.openFromBeginningUrl(row.id) : model.openUrl(row.id)
    if (url.toString().length === 0)
        return null
    return {
        url: url,
        subtitleUrl: model.subtitleUrlForOpening(row.id),
        fromBeginning: fromBeginning
    }
}
