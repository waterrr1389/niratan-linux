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

}  // namespace niratan::jiten
