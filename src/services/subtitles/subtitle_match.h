// SPDX-License-Identifier: GPL-3.0-or-later
//
// Which of a work's subtitle files belong to an episode, told from their names.
// A name is text from another site: it is only read here, never used as a path.
// What comes before a "/" in it is the folder the file lies in inside a pack,
// which can state its season.
//
// Nothing is guessed. When the files carry episode numbers and none is the one
// asked for, the answer is a conflict rather than the nearest file; and only a
// file that is certain to be the right one is suggested.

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
    bool single() const { return first == last; }
    bool operator==(const EpisodeRange&) const = default;
};

// What a name says; everything it does not say is empty.
struct FileFacts {
    // None for a half episode, "05.5".
    std::optional<EpisodeRange> episodes;
    // From the name, else from the folder it lies in, else from the number a
    // title ends in ("Title 2 - 05").
    std::optional<int> season;
    // What sets a file apart from the numbered episodes: "ova", "special",
    // "nc" for a creditless opening or ending, or the number of a half episode.
    QString extra;
    // Two-letter codes such as "ja"; a name may state two ("[CHS_JP]").
    QStringList languages;
    // What tells one release of a work from another: the group in front, or
    // what follows the source ("webrip.netflix.ja[cc]").
    QString release;
    // Ends in "/" unless it is empty.
    QString folder;
};

FileFacts facts_of(const QString& name);

struct Wanted {
    std::optional<int> episode;
    // The season the video states. A video that states none is of the first.
    std::optional<int> season;
    // As in FileFacts.
    QString extra;
    // A two-letter code.
    QString language;
    // The release chosen before, which comes first among equals.
    QString release;
};

// What a video's path asks for.
Wanted wanted_for(const QString& video_path, const QString& language);

bool of_another_season(const FileFacts& file, const Wanted& wanted);

// How well the file's language fits, lower being better: the wanted one alone,
// beside others, not stated, and another.
enum class LanguageFit { alone, among_others, not_stated, another };
LanguageFit language_fit(const FileFacts& file, const QString& language);

// Numbered as exactly the episode asked for, or neither numbered nor asked for
// one; of its season and kind; and marked with the wanted language alone.
bool states_all(const FileFacts& file, const Wanted& wanted);

// Whether a later season's file that states no season may be numbered on from
// the season before, as the lowest episode of its release is not the first.
bool may_continue_numbering(const FileFacts& file, const Wanted& wanted, int lowest_of_release);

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

// Only text files take part. Those of another season or kind come last, then
// those that cover several episodes; after that the season stated, the
// language's fit, the wanted release and the name decide.
Matched match_files(const QStringList& names, const Wanted& wanted);

// The file to offer first: one that states_all() and whose number and folder
// leave no doubt. nullopt leaves the choice to the user. Files for the episode
// in several folders are other seasons or releases, so one is only suggested
// when its folder alone states the season the video states.
std::optional<qsizetype> suggested_file(const QStringList& names, const Matched& matched,
                                        const Wanted& wanted);

// Whether the names alone cannot settle the episode: some carry no number or a
// range, or a release is numbered from later than 1, as a sequel numbered on
// from the season before is.
bool numbering_unclear(const QStringList& names);

}  // namespace niratan::subtitles
