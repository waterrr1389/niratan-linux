// SPDX-License-Identifier: GPL-3.0-or-later
//
// Reading the names of English releases: "Title.2014.S01E05.1080p.WEB-DL-GROUP",
// "Title (2019)", "Title - 1x05" or a season's "Title.S01.BluRay". What comes
// before the season or the year is the title, so a number in it is never taken
// for an episode. A name without either is read as subtitle_match.h reads it.
//
// These sites keep all seasons of a series in one entry. A file is therefore
// only certain when its names state the season, and a title when they state it;
// what a site says about a file can add a doubt, never remove one.
//
// Titles read here are keys (see english_title_key), ready to be compared.

#pragma once

#include <QString>
#include <QStringList>

#include <optional>

#include "services/subtitles/subtitle_match.h"

namespace niratan::subtitles {

// As title_key(), and also without accents and with "&" as "and".
QString english_title_key(const QString& title);

struct EnglishVideo {
    // As it stands in the name, for a search; without season and year.
    QString title;
    // The file's own name states the title. Otherwise it is a folder's.
    bool titled_itself = false;
    Wanted wanted;
};

EnglishVideo english_video(const QString& video_path);

// What a site says about a file or a pack. Everything it leaves out is unknown.
struct SiteClaims {
    // A two-letter code, or the site's own word for a language without one.
    QString language;
    std::optional<int> season;
    std::optional<int> episode;
    bool hearing_impaired = false;
};

// A file of its own: `release` is what the site calls it, `file` the name of
// the only subtitle in it. When both state something, they have to agree.
FileFacts english_file_facts(const QString& release, const QString& file, const SiteClaims& claims);

// A file with the folders it lies in, in the pack called `release`.
FileFacts english_pack_facts(const QString& release, const QString& file, const SiteClaims& claims);

// Whether a text says that a machine translated the subtitle.
bool says_machine_translated(const QString& text);

// The entry in use, taken by its name or by the user. `shared_title` tells that
// another work of the site has the same name.
struct EnglishEntry {
    QStringList names;
    QString year;
    std::optional<bool> movie;
    bool shared_title = false;
};

void know_english_entry(Wanted& wanted, const EnglishEntry& entry);

}  // namespace niratan::subtitles
