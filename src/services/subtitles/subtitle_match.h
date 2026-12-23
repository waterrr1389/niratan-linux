// SPDX-License-Identifier: GPL-3.0-or-later
//
// Which of a work's subtitle files belong to an episode, told from their names.
// A name is text from another site: it is only read here, never used as a path.
//
// Nothing is guessed. When the files carry episode numbers and none is the one
// asked for, the answer is a conflict rather than the nearest file.

#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace niratan::subtitles {

enum class FileKind {
    // srt, ass, ssa or vtt.
    text,
    // A zip archive.
    pack,
    // A 7z or rar archive, which this version cannot open.
    closed_pack,
    other,
};

FileKind kind_of(const QString& name);

struct EpisodeRange {
    int first = 0;
    int last = 0;

    bool contains(int episode) const { return first <= episode && episode <= last; }
    bool operator==(const EpisodeRange&) const = default;
};

// nullopt when the name carries no episode number.
std::optional<EpisodeRange> episodes_of(const QString& name);

// The season of an "S02E03" name; nullopt for every other way to write one.
std::optional<int> season_of(const QString& name);

// The languages a name states, as two-letter codes such as "ja". Empty when it
// states none; a name may state two ("[CHS_JP]").
QStringList languages_of(const QString& name);

// States `language` and no other.
bool is_marked(const QString& name, const QString& language);

// What tells one release of a work from another: the group in front, or what
// follows the source ("WEBRip.Netflix.ja[cc].srt"). Empty when neither shows.
QString release_of(const QString& name);

enum class Match {
    // Files for the episode.
    exact,
    // No file carries a number, or no episode was asked for: every file.
    all,
    // The files are numbered, but none is this episode.
    conflict,
    // There is no text file.
    none,
};

struct Matched {
    Match match = Match::none;
    // Indexes into the names, best first.
    QList<qsizetype> files;

    bool operator==(const Matched&) const = default;
};

struct Wanted {
    std::optional<int> episode;
    // The season the video's own name states.
    std::optional<int> season;
    // A two-letter code.
    QString language;
    // The release chosen before, which comes first among equals.
    QString release;
};

// Only text files take part. They come in the order: another season's last,
// then marked with the wanted language alone, with others beside it, unmarked,
// and marked with another; then the wanted release; then by name.
Matched match_files(const QStringList& names, const Wanted& wanted);

// The file to offer first: marked with the wanted language alone, numbered as
// the episode asked for, and not of another season. nullopt leaves the choice
// to the user.
std::optional<qsizetype> suggested_file(const QStringList& names, const Matched& matched,
                                        const Wanted& wanted);

// Whether the names alone cannot settle the episode: some carry no number or a
// range, or a release is numbered from later than 1, as a sequel numbered on
// from the season before is.
bool numbering_unclear(const QStringList& names);

}  // namespace niratan::subtitles
