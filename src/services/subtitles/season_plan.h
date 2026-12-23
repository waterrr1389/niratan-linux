// SPDX-License-Identifier: GPL-3.0-or-later
//
// Which file each video of a season gets, told from the files' names alone.
//
// The season stays with one release where it can, as the files of one release
// share their timing; a video that release leaves out takes the next one's.
// No file goes to two episodes, and nothing is guessed: a video without an
// episode, or whose episode no file carries, gets none. A file of another
// season, or an extra or half episode, is never given to a numbered one.

#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

#include "services/subtitles/subtitle_match.h"

namespace niratan::subtitles {

struct SeasonFile {
    // With the folders it lies in, in a pack.
    QString name;
    // The pack it lies in; empty for a file of its own.
    QString pack;
    FileFacts facts;
    // The pack, or what the name tells.
    QString release;
};

SeasonFile season_file(const QString& name, const QString& pack = {});

struct PlannedFile {
    enum class Why {
        found,
        // The video's name carries no episode number.
        no_episode,
        no_file,
        // There are files for the episode, but only in other languages.
        other_language,
    };

    Why why = Why::no_file;
    std::optional<qsizetype> file;
    // certain_for() holds, its folder leaves no doubt, and no other video is
    // this episode or gets this file. Anything else is for the user to decide.
    bool certain = false;
    // Not from the release the season goes by.
    bool other_release = false;
    // The site takes the file for this episode; its name does not say so.
    bool told = false;
    // Another video of the season is the same episode.
    bool shared = false;

    bool operator==(const PlannedFile&) const = default;
};

struct SeasonPlan {
    // Those with a file for some video, the one that serves most first.
    QStringList releases;
    // The one the season goes by.
    QString release;
    // One for each video.
    QList<PlannedFile> videos;
};

// `told` holds, by episode, the files a site takes for it. `release` is the
// user's choice; one that has no file here, or none, takes the first. Files
// whose names tell no release share the release "".
SeasonPlan plan_season(const QList<Wanted>& videos, const QList<SeasonFile>& files,
                       const QHash<int, QList<qsizetype>>& told, const QString& language,
                       const std::optional<QString>& release);

}  // namespace niratan::subtitles
