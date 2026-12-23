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

// A title without what its writers differ in: case, width, spaces and
// punctuation, and with its season as a plain number.
QString title_key(const QString& title);

// What a name says; everything it does not say is empty.
struct FileFacts {
    // The title as jiten::media_title reads it, a season stated apart from it
    // left out. A number alone takes the title of its folder.
    QString title;
    // None for a half episode, "05.5".
    std::optional<EpisodeRange> episodes;
    // Stated as such, in the name or else in a folder it lies in. A mere number
    // at the end of a title stays part of the title.
    std::optional<int> season;
    // The season stands apart from the episode's number, as in "Show.S02/13.srt",
    // so the number may run on from the season before. Only english_names.h
    // tells this.
    bool season_around = false;
    // The year in brackets.
    QString year;
    // What sets a file apart from the numbered episodes: "ova", "special",
    // "nc" for a creditless opening or ending, or the number of a half episode.
    // The folder it lies in can say so too.
    QString extra;
    // Two-letter codes such as "ja"; a name may state two ("[CHS_JP]").
    QStringList languages;
    // Only signs, songs or the lines forced on every viewer.
    bool partial = false;
    // Words such as "pv" or "commentary" that make it something else than the
    // episode's whole text.
    QString tags;
    // The name can be read in more than one way, or a folder it lies in calls
    // itself more than the title: "Title 2 05", "S01E05E06", "Title II/05".
    bool unclear = false;
    // What tells one release of a work from another: the group in front, or
    // what follows the source ("webrip.netflix.ja[cc]").
    QString release;
    // Ends in "/" unless it is empty.
    QString folder;
    // Files that are only taken for want of a better one: 1 for the hard of
    // hearing, 2 for what is less than the whole text. Only what a site for
    // whole series says tells this (see english_names.h); 0 otherwise.
    int lesser = 0;
};

FileFacts facts_of(const QString& name);

// What to read a file of a pack by: what the pack calls itself holds for all
// that is in it, as a folder's name does. Without a pack, the name itself.
QString name_in_pack(const QString& pack, const QString& name);

// A text subtitle to choose, for one video or for one of a season.
struct SeasonFile {
    // With the folders it lies in, in a pack.
    QString name;
    // The pack it lies in; empty for a file of its own.
    QString pack;
    FileFacts facts;
    // The pack, or what the name tells.
    QString release;
    // Which of the site's downloads holds it.
    qsizetype source = -1;
};

SeasonFile season_file(const QString& name, const QString& pack = {});

// What the files share whose numbers are one count: `release`, and for those
// with season_around the season of their pack.
QString numbering_of(const SeasonFile& file, const QString& release);
// Whether the file's number may be the first one of its count.
bool may_begin(const SeasonFile& file);

// What a video asks for.
struct Wanted {
    std::optional<int> episode;
    // The season the video states. A video that states none is of the first.
    std::optional<int> season;
    // As in FileFacts.
    QString year;
    QString extra;
    QString tags;
    bool unclear = false;
    // The title_key() of every name the work is known by, without its season:
    // the video's own title, and the entry's names once know_entry() has them.
    QStringList titles;
    // The entry in use is of the video's season, so its files need not say so.
    bool entry_fits = false;
    // Those of `titles` that another work goes by as well. A file that has one of
    // these, or none, has to state the year.
    QStringList shared_titles;
    // A two-letter code.
    QString language;
    // The release chosen before, or the video's own, which comes first among
    // equals.
    QString release;
};

// What a video's path asks for.
Wanted wanted_for(const QString& video_path, const QString& language);

// The title to look for, with the season the path states ("Title 2").
QString season_title(const QString& video_path);

// Takes in the names of the entry the user confirmed or whose name is the
// title. An entry that calls itself a later part without saying which season
// that is never fits, unless its name is the video's title; then the season
// it states is the video's. An entry of another year makes everything unclear.
void know_entry(Wanted& wanted, const QStringList& entry_names);

bool of_another_season(const FileFacts& file, const Wanted& wanted);

// Without a year in brackets, by which names on a site tell two works apart.
QString without_year(const QString& title);
// The year a video's path or a file's name states; empty when it states none.
QString year_of(const QString& path);

// How well the file's language fits, lower being better: the wanted one alone,
// beside others, not stated, and another.
enum class LanguageFit { alone, among_others, not_stated, another };
LanguageFit language_fit(const FileFacts& file, const QString& language);

// Whether the file is the video's beyond doubt. Neither name may be unclear,
// nor say something else than the other in its tags. It has to have one of the
// work's names, or none; be numbered as exactly this episode, or neither
// numbered nor asked for by one; be of this season, year and kind; and hold the
// whole text in the wanted language alone. Whatever is left open makes it
// uncertain: a file for the user to choose. Files that do not state their season
// count only in an entry that fits, and for a later season only when their
// release starts at 1, as others may be numbered on from the season before.
// `lowest_of_release` is the first episode its release has.
bool certain_for(const FileFacts& file, const Wanted& wanted, int lowest_of_release);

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
Matched match_files(const QList<SeasonFile>& files, const Wanted& wanted);
Matched match_files(const QStringList& names, const Wanted& wanted);

// The file to offer first: one that is certain and whose folder leaves no
// doubt. nullopt leaves the choice to the user. Files for the episode
// in several folders are other seasons or releases, so one is only suggested
// when its folder alone states the season the video states.
std::optional<qsizetype> suggested_file(const QList<SeasonFile>& files, const Matched& matched,
                                        const Wanted& wanted);
std::optional<qsizetype> suggested_file(const QStringList& names, const Matched& matched,
                                        const Wanted& wanted);

// Whether the names alone cannot settle the episode: some carry no number or a
// range, or a release is numbered from later than 1, as a sequel numbered on
// from the season before is.
bool numbering_unclear(const QStringList& names);

}  // namespace niratan::subtitles
