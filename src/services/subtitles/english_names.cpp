// SPDX-License-Identifier: GPL-3.0-or-later

#include "english_names.h"

#include <QRegularExpression>

#include <algorithm>

#include "services/jiten/media_title.h"

namespace niratan::subtitles {
namespace {

const auto kIgnoreCase = QRegularExpression::CaseInsensitiveOption;
const auto kEnglish = QStringLiteral("en");

struct Name {
    // As written; empty when the name states none.
    QString title;
    FileFacts facts;
    // It has the shape of a release's name, with a season or a year.
    bool shaped = false;
};

QString base_name(const QString& path) {
    return path.mid(path.lastIndexOf(u'/') + 1);
}

// Without the title: words that make a file something else than the whole text
// of the work's usual version.
QString tags_after_title(const QString& rest) {
    static const QRegularExpression words(
        QStringLiteral(
            R"((?<![a-z0-9])(?:(sample|trailer|preview|recap|commentary|featurettes?|bonus|extras?|)"
            R"(behind the scenes|deleted scenes?|lyrics|karaoke)|((?:cd|disc|disk|part|pt)\s?\d)|)"
            R"((extended|unrated|uncut|theatrical|director'?\s?s? cut|dc|final cut|)"
            R"(special edition|imax))(?![a-z0-9]))"),
        kIgnoreCase);
    QStringList found;
    for (const auto& match : words.globalMatch(rest)) {
        found.append(match.captured().toLower().remove(u' ').remove(u'\''));
    }
    found.sort();
    found.removeDuplicates();
    return found.join(u' ');
}

bool says_partial(const QString& text) {
    static const QRegularExpression words(
        QStringLiteral(R"((?<![a-z0-9])(?:(?:eng?|english)?\s?forced|foreign\s?parts?|)"
                       R"(signs?|songs?|non\s?english\s?parts?)(?![a-z0-9]))"),
        kIgnoreCase);
    return words.match(text).hasMatch();
}

bool says_hearing_impaired(const QString& text) {
    static const QRegularExpression removed(
        QStringLiteral(R"((?<![a-z0-9])(?:non\s?(?:hi|sdh)|(?:hi|sdh|cc)\s?removed?|)"
                       R"((?:removed?|no)\s?(?:hi|sdh|cc))(?![a-z0-9]))"),
        kIgnoreCase);
    static const QRegularExpression words(
        QStringLiteral(
            R"((?<![a-z0-9])(?:sdh|hi|cc|hearing\s?impaired|closed\s?captions?)(?![a-z0-9]))"),
        kIgnoreCase);
    return !removed.match(text).hasMatch() && words.match(text).hasMatch();
}

// "Title (2014)" and "Title 2014" become the title and its year.
void split_year(QString& title, QString& year) {
    static const QRegularExpression at_end(
        QStringLiteral(R"(^(.*\w.*?)[\s(\[]+((?:19|20)\d\d)[\])]?[\s-]*$)"),
        QRegularExpression::UseUnicodePropertiesOption);
    if (const auto match = at_end.match(title); match.hasMatch()) {
        year = match.captured(2);
        title = match.captured(1);
    }
}

QString cleaned_title(QString title) {
    static const QRegularExpression whole_series(
        QStringLiteral(R"([\s(\[-]+(?:the\s+)?(?:complete|full)(?:\s+(?:series|seasons?|)"
                       R"(collection))?[\s)\]]*$)"),
        kIgnoreCase);
    title.remove(whole_series);
    while (!title.isEmpty() && QStringLiteral(" -([").contains(title.back())) {
        title.chop(1);
    }
    return title.simplified();
}

// Reads one name, a file's or a folder's, without anything around it.
Name read(const QString& given) {
    static const QRegularExpression in_front(
        QStringLiteral(R"(^(?:subdl(?:\.com)?\s*:+\s*|\[[^\]]*\]\s*(?=\S)|www\.\S+\s+-\s+))"),
        kIgnoreCase);
    static const QRegularExpression half(QStringLiteral(R"(E\d+\.5(?!\d))"), kIgnoreCase);
    static const QRegularExpression crossed(
        QStringLiteral(R"((?<![a-z0-9])(\d{1,2})x(\d{2,3})(?![a-z0-9]))"), kIgnoreCase);
    static const QRegularExpression episode(
        QStringLiteral(R"(^(.*?)(?<![a-z0-9])S(?:eason\s?)?(\d{1,2})[\s,-]*(?:E|Ep|Episode)\s*)"
                       R"((\d{1,4})((?:[\s+&,~-]*E(?:p)?\s?\d{1,4}|[+&~-]\d{1,3}(?![a-z0-9]))*))"
                       R"((?:v\d)?([a-d]?)(?![a-z0-9])(.*)$)"),
        kIgnoreCase);
    static const QRegularExpression season(
        QStringLiteral(
            R"(^(.*?)(?<![a-z0-9])(?|(?:S|Seasons?\s?)(\d{1,2})|)"
            R"((\d{1,2})(?:st|nd|rd|th) Season)((?:\s?[-~&+]\s?(?:S|Season\s?)|[-~&+])\d{1,2})?)"
            R"((?![a-z0-9])(.*)$)"),
        kIgnoreCase);
    static const QRegularExpression film(
        QStringLiteral(R"(^(.*\w.*)[\s(\[]+((?:19|20)\d\d)(?![a-z0-9])[\])]?(.*)$)"),
        kIgnoreCase | QRegularExpression::UseUnicodePropertiesOption);
    // What stands for an episode where no season is stated.
    static const QRegularExpression numbered(
        QStringLiteral(
            R"(^\s*-?\s*\d{1,3}(?:v\d)?(?![a-z0-9])|(?<![a-z0-9])(?:E|Ep|Episode)\s?\d)"),
        kIgnoreCase);
    static const QRegularExpression number_next(
        QStringLiteral(R"(^\s(?:(?:and|[&+-])\s)?\d{1,3}(?![a-z0-9]))"), kIgnoreCase);
    static const QRegularExpression last_number(QStringLiteral(R"((\d+)\D*$)"));

    QString stem = given;
    if (kind_of(stem) != FileKind::other) {
        stem.truncate(stem.lastIndexOf(u'.'));
    }
    // The group in front is part of the release only.
    const auto plain = facts_of(stem + QStringLiteral(".srt"));
    stem.remove(in_front);
    Name name;
    FileFacts& facts = name.facts;
    facts.release = plain.release;
    facts.unclear = half.match(stem).hasMatch();
    QString text = stem;
    text = text.replace(u'_', u' ').replace(u'.', u' ').simplified();
    text.replace(crossed, QStringLiteral("S\\1E\\2"));
    QString rest;
    if (const auto match = episode.match(text); match.hasMatch()) {
        name.shaped = true;
        name.title = match.captured(1);
        facts.season = match.captured(2).toInt();
        const int first = match.captured(3).toInt();
        const QString more = last_number.match(match.captured(4)).captured(1);
        facts.episodes = EpisodeRange{first, more.isEmpty() ? first : more.toInt()};
        rest = match.captured(6);
        facts.unclear = facts.unclear || !match.captured(5).isEmpty() || !more.isEmpty() ||
            number_next.match(rest).hasMatch() || episode.match(rest).hasMatch();
        split_year(name.title, facts.year);
    } else if (const auto pack = season.match(text); pack.hasMatch()) {
        name.shaped = true;
        name.title = pack.captured(1);
        if (pack.captured(3).isEmpty()) {
            facts.season = pack.captured(2).toInt();
        }
        rest = pack.captured(4);
        // "Show S2 - 05" and "Season 1 Ep. 05"
        if (numbered.match(rest).hasMatch()) {
            facts.episodes = plain.episodes;
            facts.unclear = facts.unclear || !facts.episodes;
        }
        split_year(name.title, facts.year);
    } else if (const auto dated = film.match(text);
               dated.hasMatch() && !numbered.match(dated.captured(3)).hasMatch()) {
        name.shaped = true;
        name.title = dated.captured(1);
        facts.year = dated.captured(2);
        rest = dated.captured(3);
    } else {
        // "Show - 05", "05" or a film without its year. What the title is and
        // what follows it cannot be told apart, so every word counts.
        facts = plain;
        name.title = without_year(plain.title);
        rest = text;
    }
    if (name.shaped) {
        // As written, since a code at the end stands after a dot; and without
        // the title, whose words may name a language.
        facts.languages =
            facts_of(QStringLiteral("x.") + stem.right(rest.size()) + QStringLiteral(".srt"))
                .languages;
        facts.extra = facts.season == 0 ? QStringLiteral("special") : QString();
        facts.tags = tags_after_title(rest);
    } else if (const QString tags = tags_after_title(rest); !tags.isEmpty()) {
        facts.tags = (facts.tags + u' ' + tags).trimmed();
    }
    facts.partial = facts.partial || says_partial(rest);
    facts.lesser = facts.partial ? 2 : says_hearing_impaired(rest) ? 1 : 0;
    name.title = cleaned_title(name.title);
    facts.title = english_title_key(name.title);
    return name;
}

// Whether two names state different things. What only one states is no conflict.
bool disagree(const FileFacts& left, const FileFacts& right) {
    return (!left.title.isEmpty() && !right.title.isEmpty() && left.title != right.title) ||
        (left.season && right.season && left.season != right.season) ||
        (left.episodes && right.episodes && left.episodes != right.episodes) ||
        (!left.year.isEmpty() && !right.year.isEmpty() && left.year != right.year);
}

void add_claims(FileFacts& facts, const SiteClaims& claims) {
    if (!claims.language.isEmpty() && !facts.languages.contains(claims.language)) {
        facts.languages.append(claims.language);
    }
    if (claims.hearing_impaired) {
        facts.lesser = std::max(facts.lesser, 1);
    }
    facts.unclear = facts.unclear ||
        (claims.season && facts.season && claims.season != facts.season) ||
        (claims.episode && facts.episodes && !facts.episodes->contains(*claims.episode));
}

// A file of a pack. Packs often put the episode's number before the name of the
// whole release, "05 Show.S01.WEB", or before the episode's own title. Such a
// number counts when the site gives the file the same episode, and the season
// that follows it says nothing about how it counts.
FileFacts member_facts(const QString& name, const SiteClaims& claims, const QString& pack_title) {
    static const QRegularExpression in_front(
        QStringLiteral(R"(^(\d{1,3})(?:\s*[-._]\s*|\s+)(\D.*)$)"));
    const Name whole = read(name);
    const auto match = in_front.match(name);
    const int number = match.captured(1).toInt();
    const bool in_title = whole.shaped && whole.facts.episodes && whole.facts.title == pack_title;
    if (!match.hasMatch() || claims.episode != number || in_title) {
        return whole.facts;
    }
    const Name rest = read(match.captured(2));
    FileFacts facts = rest.facts;
    if (!rest.shaped) {
        // An episode's own title says nothing about the work.
        facts.title.clear();
        facts.season.reset();
        facts.year.clear();
        // "05 - 06" may be either, or both.
        facts.unclear = facts.unclear || facts.episodes;
    }
    if (!facts.episodes) {
        facts.episodes = EpisodeRange{number, number};
        facts.season_around = true;
    }
    return facts;
}

bool is_extras_folder(const QString& folder) {
    static const QRegularExpression extras(
        QStringLiteral(R"(^(?:SPs?|Specials?|Extras?|Bonus|Featurettes?|Trailers?|)"
                       R"(Behind the Scenes|Deleted Scenes|Season\s*0+|S0+)$)"),
        kIgnoreCase);
    return extras.match(folder.trimmed()).hasMatch();
}

// Takes from a folder or pack what the name in it leaves out, and doubts what
// the two say differently.
void take_from(FileFacts& facts, const Name& around) {
    if (around.shaped || !around.facts.title.isEmpty()) {
        // What a pack says of its episodes is about all of them.
        FileFacts said = around.facts;
        said.episodes.reset();
        facts.unclear = facts.unclear || disagree(facts, said);
    }
    if (facts.title.isEmpty()) {
        facts.title = around.facts.title;
    }
    if (!facts.season) {
        facts.season = around.facts.season;
    }
    if (facts.year.isEmpty()) {
        facts.year = around.facts.year;
    }
    if (facts.tags.isEmpty()) {
        facts.tags = around.facts.tags;
    }
    facts.partial = facts.partial || around.facts.partial;
    facts.lesser = std::max(facts.lesser, around.facts.lesser);
}

// The folder a video lies in, and the one above when that only names a season.
QStringList folders_of(const QString& path) {
    QStringList folders;
    const QString direct = path.section(u'/', -2, -2);
    if (!direct.isEmpty()) {
        folders.append(direct);
        const auto name = read(direct);
        if (name.shaped && name.title.isEmpty() && !path.section(u'/', -3, -3).isEmpty()) {
            folders.append(path.section(u'/', -3, -3));
        }
    }
    return folders;
}

// What a video that states its season or year by itself asks for.
void read_shaped(EnglishVideo& video, const Name& name, const QStringList& folders) {
    Wanted& wanted = video.wanted;
    const FileFacts& facts = name.facts;
    video.title = name.title;
    wanted.season = facts.season;
    wanted.year = facts.year;
    wanted.extra = facts.extra;
    wanted.tags = facts.tags;
    wanted.unclear = facts.unclear;
    wanted.episode = facts.episodes ? std::optional(facts.episodes->first) : std::nullopt;
    QString title = facts.title;
    for (const auto& folder : folders) {
        if (is_extras_folder(folder)) {
            wanted.extra = QStringLiteral("special");
            continue;
        }
        const Name around = read(folder);
        if (title.isEmpty()) {
            title = around.facts.title;
            video.title = around.title;
        }
        const bool same_title = around.facts.title == title;
        // "Show II" or "Show UK" may well be another work than "Show".
        const bool longer_title = !same_title && around.facts.title.startsWith(title);
        const bool other_season =
            wanted.season && around.facts.season && wanted.season != around.facts.season;
        const bool other_year = same_title && !wanted.year.isEmpty() &&
            !around.facts.year.isEmpty() && wanted.year != around.facts.year;
        wanted.unclear = wanted.unclear || longer_title || other_season || other_year;
        if (same_title && wanted.year.isEmpty()) {
            wanted.year = around.facts.year;
        }
        if (!wanted.season) {
            wanted.season = around.facts.season;
        }
    }
    wanted.titles = {title};
}

}  // namespace

QString english_title_key(const QString& title) {
    static const QRegularExpression marks(QStringLiteral(R"(\p{Mn}+)"),
                                          QRegularExpression::UseUnicodePropertiesOption);
    QString plain = title.normalized(QString::NormalizationForm_KD).remove(marks);
    plain.replace(u'&', QStringLiteral(" and "));
    return title_key(plain);
}

EnglishVideo english_video(const QString& video_path) {
    const Name name = read(base_name(video_path).section(u'.', 0, -2));
    EnglishVideo video;
    if (name.shaped) {
        video.wanted.language = kEnglish;
        read_shaped(video, name, folders_of(video_path));
        video.titled_itself = !name.title.isEmpty();
    } else {
        video.wanted = wanted_for(video_path, kEnglish);
        video.wanted.tags = name.facts.tags;
        video.title = without_year(jiten::media_title(video_path).title);
        const QString number = u' ' + QString::number(video.wanted.season.value_or(1));
        if (video.wanted.season && video.title.endsWith(number)) {
            video.title.chop(number.size());
        }
        video.wanted.titles = {english_title_key(video.title)};
        video.titled_itself = !jiten::media_title(base_name(video_path)).title.isEmpty();
    }
    video.wanted.release = name.facts.release;
    return video;
}

FileFacts english_file_facts(const QString& release, const QString& file,
                             const SiteClaims& claims) {
    FileFacts facts = read(release).facts;
    const Name inside = read(base_name(file));
    if (!facts.episodes && inside.facts.episodes && !facts.unclear && facts.season) {
        return english_pack_facts(release, file, claims);
    }
    // "English.srt" states nothing about the work.
    FileFacts said = inside.facts;
    if (!inside.shaped) {
        said.title.clear();
    }
    facts.unclear = facts.unclear || said.unclear || disagree(facts, said) ||
        ((inside.shaped || !said.tags.isEmpty()) && facts.tags != said.tags) ||
        facts.title.isEmpty();
    facts.partial = facts.partial || said.partial;
    facts.lesser = std::max(facts.lesser, said.lesser);
    for (const auto& language : said.languages) {
        if (!facts.languages.contains(language)) {
            facts.languages.append(language);
        }
    }
    add_claims(facts, claims);
    return facts;
}

FileFacts english_pack_facts(const QString& release, const QString& file,
                             const SiteClaims& claims) {
    const Name pack = read(release);
    FileFacts facts = member_facts(base_name(file), claims, pack.facts.title);
    facts.season_around = facts.season_around || !facts.season;
    QStringList folders = file.split(u'/', Qt::SkipEmptyParts);
    folders.removeLast();
    for (auto folder = folders.crbegin(); folder != folders.crend(); ++folder) {
        if (is_extras_folder(*folder)) {
            facts.extra = QStringLiteral("special");
        } else {
            take_from(facts, read(*folder));
        }
    }
    take_from(facts, pack);
    if (facts.season == 0) {
        facts.extra = QStringLiteral("special");
    }
    facts.unclear = facts.unclear || facts.title.isEmpty();
    facts.folder = file.left(file.lastIndexOf(u'/') + 1);
    add_claims(facts, claims);
    return facts;
}

bool says_machine_translated(const QString& text) {
    static const QRegularExpression words(
        QStringLiteral(R"((?<![a-z0-9])(?:(?:ai|machine|google|auto(?:matic(?:ally)?)?|chatgpt|)"
                       R"(deepl)[\s._-]*(?:generated|translat\w*)|translated\s+(?:by|with)\s+)"
                       R"((?:ai|google|chatgpt|deepl)(?![a-z0-9])|subdl[\s._-]+ai(?![a-z0-9])))"
                       // SubDL's own note, in Persian.
                       R"(|ترجمه\s*ماشینی)"),
        kIgnoreCase);
    return words.match(text).hasMatch();
}

void know_english_entry(Wanted& wanted, const EnglishEntry& entry) {
    for (const auto& name : entry.names) {
        const QString key = english_title_key(without_year(name));
        if (key.isEmpty()) {
            continue;
        }
        if (!wanted.titles.contains(key)) {
            wanted.titles.append(key);
        }
        if (entry.shared_title && !wanted.shared_titles.contains(key)) {
            wanted.shared_titles.append(key);
        }
    }
    const bool other_year =
        !wanted.year.isEmpty() && !entry.year.isEmpty() && wanted.year != entry.year;
    // A series' video without an episode, or a film's with one, is something
    // the names do not explain.
    const bool other_kind = !entry.movie || *entry.movie == wanted.episode.has_value();
    // Anime is often numbered through, or named without its season, while the
    // entry holds them all.
    const bool any_season = entry.movie == false && !wanted.season;
    wanted.unclear = wanted.unclear || other_year || other_kind || any_season;
    if (wanted.year.isEmpty()) {
        wanted.year = entry.year;
    }
    wanted.entry_fits = entry.movie.value_or(false);
}

}  // namespace niratan::subtitles
