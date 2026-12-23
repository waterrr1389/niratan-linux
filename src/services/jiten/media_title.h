// SPDX-License-Identifier: GPL-3.0-or-later
//
// The work and episode a video file belongs to, guessed from its name.

#pragma once

#include <QString>

#include <optional>

namespace niratan::jiten {

struct MediaTitle {
    // Empty when neither the file nor its folder names a work.
    QString title;
    std::optional<int> episode;

    bool operator==(const MediaTitle&) const = default;
};

// Release groups, resolutions, years and a first season are dropped from the
// title; a later season stays in it as a plain number, as Jiten lists such works
// on their own. A file named only by its number takes its folder's title.
MediaTitle media_title(const QString& path);

// The title with its season as a plain number and without a first one. Jiten
// lists a later season as "Title 2" and finds little under "Season 2", "2nd
// Season" or "第二期".
QString with_plain_season(QString title);

}  // namespace niratan::jiten
