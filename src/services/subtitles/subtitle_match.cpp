// SPDX-License-Identifier: GPL-3.0-or-later

#include "subtitle_match.h"

#include <QCollator>
#include <QHash>
#include <QMap>
#include <QRegularExpression>

#include <algorithm>
#include <tuple>

#include "services/jiten/media_title.h"

namespace niratan::subtitles {
namespace {

const auto kIgnoreCase = QRegularExpression::CaseInsensitiveOption;

QString without_extension(const QString& name) {
    return kind_of(name) == FileKind::other ? name : name.left(name.lastIndexOf(u'.'));
}

// The languages one word stands for; empty for any other word.
QStringList languages_of_word(const QString& word) {
    static const QHash<QString, QStringList> words = [] {
        QHash<QString, QStringList> result;
        const auto add = [&result](const char* language, std::initializer_list<const char*> names) {
            for (const char* name : names) {
                result.insert(QString::fromLatin1(name), {QString::fromLatin1(language)});
            }
        };
        add("ja", {"ja", "jp", "jpn", "jap", "japanese"});
        add("en", {"en", "eng", "english"});
        add("zh", {"zh", "zho", "chi", "chs", "cht", "sc", "tc", "chinese"});
        add("ko", {"ko", "kor", "korean"});
        add("fr", {"fr", "fre", "fra"});
        add("de", {"de", "ger", "deu"});
        add("es", {"es", "spa"});
        add("pt", {"pt", "por"});
        add("it", {"it", "ita"});
        add("ru", {"ru", "rus"});
        add("id", {"id", "ind"});
        add("vi", {"vi", "vie"});
        add("th", {"th", "tha"});
        add("ar", {"ar", "ara"});
        for (const char* both : {"jpsc", "jptc", "scjp", "tcjp"}) {
            result.insert(QString::fromLatin1(both), {"ja", "zh"});
        }
        return result;
    }();
    return words.value(word.toLower());
}

void add_new(QStringList& languages, const QStringList& more) {
    for (const auto& language : more) {
        if (!languages.contains(language)) {
            languages.append(language);
        }
    }
}

// Every part of `text` must name a language, so that "[BD JP]" states none.
QStringList languages_of_parts(const QString& text) {
    static const QRegularExpression separator(QStringLiteral(R"([\s&+_,/-]+)"));
    QStringList result;
    for (const auto& part : text.split(separator, Qt::SkipEmptyParts)) {
        const auto languages = languages_of_word(part);
        if (languages.isEmpty()) {
            return {};
        }
        add_new(result, languages);
    }
    return result;
}

// "Show.ja[cc].forced" ends in the language of the file.
QStringList languages_at_end(const QString& stem) {
    static const QRegularExpression note(QStringLiteral(R"(\s*[\[(][^\])]*[\])]$)"));
    static const QStringList kinds{"cc", "sdh", "hi", "forced", "full", "default"};
    QStringList parts = stem.split(u'.');
    while (parts.size() > 2 && kinds.contains(parts.last().toLower())) {
        parts.removeLast();
    }
    if (parts.size() < 2) {
        return {};
    }
    // What follows the language is its region or script: "pt-BR", "zh-Hans".
    QStringList result;
    for (const auto& part : parts.last().remove(note).split(u'-')) {
        const auto languages = languages_of_word(part);
        if (result.isEmpty() && languages.isEmpty()) {
            return {};
        }
        add_new(result, languages);
    }
    return result;
}

// A number alone is an episode only once nothing follows it: "05.ja" is 05.
QString without_language(QString stem) {
    while (!languages_at_end(stem).isEmpty()) {
        stem.truncate(stem.lastIndexOf(u'.'));
    }
    return stem;
}

std::optional<int> episode_in(const QString& stem) {
    return jiten::media_title(stem + QStringLiteral(".srt")).episode;
}

// "5.5" for "Show - 05.5" and "Show.S01E05.5"; empty for any other name. The
// number is part of a title, as in "2.5 Jigen - 03", when the episode is found
// without it as well.
QString half_episode(const QString& stem) {
    static const QRegularExpression half(QStringLiteral(R"((?<![\d.])0*(\d{1,4}\.5)(?!\d))"));
    const auto match = half.match(stem);
    if (!match.hasMatch()) {
        return {};
    }
    const auto episode = episode_in(stem);
    QString rest = stem;
    rest.remove(match.capturedStart(), match.capturedLength());
    return episode && episode_in(rest) == episode ? QString() : match.captured(1);
}

QString kind_of_extra(const QRegularExpressionMatch& match) {
    return match.hasCaptured(1) ? QStringLiteral("ova")
        : match.hasCaptured(2)  ? QStringLiteral("nc")
                                : QStringLiteral("special");
}

QString extra_of(const QString& path) {
    static const QRegularExpression extra(
        QStringLiteral(R"((?<![a-z])(?:(OVA|OAD)|(NC(?:OP|ED))|(SP|Specials?|S00E))[\s._-]*\d)"),
        kIgnoreCase);
    static const QRegularExpression folder(
        QStringLiteral(R"(^(?:(OVAs?|OADs?)|(NC(?:OP|ED)s?)|)"
                       R"((SPs?|Specials?|Extras?|Season\s*0+|S0+|特典|映像特典))$)"),
        kIgnoreCase);
    const QString stem = path.mid(path.lastIndexOf(u'/') + 1);
    if (const auto match = extra.match(stem); match.hasMatch()) {
        return kind_of_extra(match);
    }
    if (const QString half = half_episode(stem); !half.isEmpty()) {
        return half;
    }
    const auto match = folder.match(path.section(u'/', -2, -2));
    return match.hasMatch() ? kind_of_extra(match) : QString();
}

std::optional<int> stated_season(const QString& text) {
    static const QRegularExpression season(
        QStringLiteral(R"((?<![a-z0-9])(?|S(\d{1,2})[\s._-]*E\d|S(\d{1,2})(?![a-z0-9])|)"
                       R"(Season[\s._]*(\d{1,2})(?!\d)|(\d{1,2})(?:st|nd|rd|th)[\s._]+Season))"),
        kIgnoreCase);
    static const QRegularExpression japanese(QStringLiteral("第([1-9一二三四五六七八九])期"));
    if (const auto match = season.match(text); match.hasMatch()) {
        return match.captured(1).toInt();
    }
    const QString number = japanese.match(text).captured(1);
    if (number.isEmpty()) {
        return std::nullopt;
    }
    return number.front().isDigit() ? number.toInt()
                                    : int(QStringLiteral("一二三四五六七八九").indexOf(number)) + 1;
}

// A file in "Season 2" or "Show S2/Subs" is of that season; what lies further
// up says little about it. `path` ends in no extension.
std::optional<int> season_of(const QString& path) {
    const QStringList parts = path.split(u'/', Qt::SkipEmptyParts);
    for (qsizetype up = 0; up < std::min<qsizetype>(3, parts.size()); ++up) {
        if (const auto season = stated_season(parts.at(parts.size() - 1 - up))) {
            return season;
        }
    }
    return std::nullopt;
}

// The number a title ends in when it may well be a season's: "Title 2". Larger
// ones are mostly the title's own, as in "Persona 5".
std::optional<int> number_at_end(const QString& title) {
    static const QRegularExpression number(
        QStringLiteral(R"((?<!Part|Cour|Movie|Film|Vol\.)\s([2-4])$)"), kIgnoreCase);
    const auto match = number.match(title);
    return match.hasMatch() ? std::optional(match.captured(1).toInt()) : std::nullopt;
}

QString without_season(const QString& title, std::optional<int> season) {
    const QString number = u' ' + QString::number(season.value_or(1));
    return season && title.endsWith(number) ? title.chopped(number.size()) : title;
}

QString tags_of(const QString& path) {
    static const QRegularExpression words(
        QStringLiteral(R"((?<![\p{L}\p{N}])(OVA|OAD|SP|Specials?|PV|CM|OP|ED|NCOP|NCED|Previews?|)"
                       R"(Commentary|Menu|Signs?|Songs?|Lyrics|Karaoke|Forced)(?![\p{L}])|)"
                       R"((予告|コメンタリー|特典|総集編|歌詞|看板))"),
        kIgnoreCase | QRegularExpression::UseUnicodePropertiesOption);
    QStringList found;
    for (const auto& match : words.globalMatch(path)) {
        found.append(match.captured().toLower());
    }
    found.sort();
    found.removeDuplicates();
    return found.join(u' ');
}

// Two numbers side by side, of which either may be the episode, or a number
// that stands for more or less than one episode.
bool number_unclear(QString stem) {
    static const QRegularExpression marked(QStringLiteral(R"((?<![a-z])E\d|第\d+[話回])"),
                                           kIgnoreCase);
    static const QRegularExpression two(
        QStringLiteral(R"((?:^|[\s_])\d{1,3}[\s_]+\d{1,4}(?:v\d)?(?!\w))"), kIgnoreCase);
    static const QRegularExpression joined(
        QStringLiteral(R"((?<![a-z])E\d+(?:[\s+&,._-]*E\d|[a-u](?![a-z]))|\d\s*[+&＋＆]\s*\d)"),
        kIgnoreCase);
    if (joined.match(stem).hasMatch()) {
        return true;
    }
    if (!stem.contains(u' ')) {
        stem.replace(u'.', u' ');
    }
    return !marked.match(stem).hasMatch() && two.match(stem).hasMatch();
}

// Whether a folder calls itself more than the title it should be of.
bool folder_unclear(const QString& folder, const QString& title) {
    static const QRegularExpression other(
        QStringLiteral(R"(^(?:\d{1,2}|Bonus|Movies?|Films?|映画|劇場版)$)"), kIgnoreCase);
    const QString own = title_key(title);
    const QString named = title_key(without_season(
        jiten::media_title(folder + QStringLiteral("/01.srt")).title, stated_season(folder)));
    if (!own.isEmpty() && (named == own || title_key(folder) == own)) {
        return false;
    }
    return other.match(folder).hasMatch() || (!own.isEmpty() && named.startsWith(own));
}

// The folder directly above, and one more when that only names a season.
QStringList folders_near(const QString& path) {
    static const QRegularExpression season(QStringLiteral(R"(^(?:S|Season\s*)\d+$)"), kIgnoreCase);
    QStringList result;
    const QString direct = path.section(u'/', -2, -2);
    if (!direct.isEmpty()) {
        result.append(direct);
        const QString above = path.section(u'/', -3, -3);
        if (season.match(direct).hasMatch() && !above.isEmpty()) {
            result.append(above);
        }
    }
    return result;
}

bool any_unclear(const QStringList& folders, const QString& title) {
    return std::ranges::any_of(
        folders, [&title](const QString& folder) { return folder_unclear(folder, title); });
}

// Only what stands apart from the title counts: a show may be about songs.
bool is_partial(const QString& stem) {
    static const QRegularExpression words(
        QStringLiteral(
            R"((?:[\[(][^\])]*|\.)\b(?:forced|signs?|songs?|karaoke|lyrics|歌詞|看板)\b)"),
        kIgnoreCase);
    return words.match(stem).hasMatch();
}

QList<qsizetype> text_files(const QList<SeasonFile>& files) {
    QList<qsizetype> result;
    for (qsizetype index = 0; index < files.size(); ++index) {
        if (kind_of(files.at(index).name) == FileKind::text) {
            result.append(index);
        }
    }
    return result;
}

QList<SeasonFile> files_of(const QStringList& names) {
    QList<SeasonFile> files;
    for (const auto& name : names) {
        files.append({.name = name, .pack = {}, .facts = facts_of(name), .release = {}});
    }
    return files;
}

std::optional<EpisodeRange> episodes_of(const QString& name) {
    static const QRegularExpression date(QStringLiteral(R"((19|20)\d\d[-._]\d\d[-._]\d\d)"));
    // "05-06" and "E05-E06"; with spaces only in brackets, as "Show 2 - 05" is
    // a title and an episode.
    static const QRegularExpression range(
        QStringLiteral(R"((?<![\d.-])(\d{1,4})(?:v\d)?(?:[-~〜～]|(?<=[\[(]\d{2})\s+[-~]\s+))"
                       R"((?:EP?)?(\d{1,4})(?![\d-]))"),
        kIgnoreCase);
    QString stem = without_language(without_extension(name));
    stem.remove(date);
    if (!half_episode(stem).isEmpty()) {
        return std::nullopt;
    }
    if (const auto match = range.match(stem); match.hasMatch()) {
        const EpisodeRange episodes{match.captured(1).toInt(), match.captured(2).toInt()};
        const bool years = episodes.first >= 1900 && episodes.last < 2100;
        const bool padded =
            match.captured(2).startsWith(u'0') && !match.captured(1).startsWith(u'0');
        if (episodes.first < episodes.last && !years && !padded) {
            return episodes;
        }
    }
    const auto episode = jiten::media_title(stem + QStringLiteral(".srt")).episode;
    return episode ? std::optional(EpisodeRange{*episode, *episode}) : std::nullopt;
}

QStringList languages_of(const QString& name) {
    static const QRegularExpression bracket(QStringLiteral(R"([\[(]([^\[\]()]+)[\])])"));
    static const QRegularExpression japanese(
        QStringLiteral(R"(日本語|日语|日語|日文|[简繁]日|日[简繁]|\bJapanese\b)"), kIgnoreCase);
    static const QRegularExpression chinese(
        QStringLiteral(R"(中文|[简簡繁][体體]|[简繁]日|日[简繁])"));
    static const QRegularExpression english(QStringLiteral(R"(英語|英语|\bEnglish\b)"),
                                            kIgnoreCase);
    const QString stem = without_extension(name);
    QStringList result = languages_at_end(stem);
    if (!result.isEmpty()) {
        return result;
    }
    for (const auto& match : bracket.globalMatch(stem)) {
        add_new(result, languages_of_parts(match.captured(1)));
    }
    for (const auto& [words, language] :
         {std::pair(&japanese, "ja"), std::pair(&chinese, "zh"), std::pair(&english, "en")}) {
        if (words->match(stem).hasMatch()) {
            add_new(result, {QString::fromLatin1(language)});
        }
    }
    return result;
}

QString release_of(const QString& name) {
    static const QRegularExpression group(QStringLiteral(R"(^\s*\[([^\]]+)\])"));
    static const QRegularExpression source(
        QStringLiteral(R"(\b(WEB-?Rip|WEB-?DL|WEB|Blu-?Ray|BD-?Rip|BD|DVD-?Rip|HDTV)\b.*$)"),
        kIgnoreCase);
    const QString stem = without_extension(name).toLower();
    if (const auto match = group.match(stem); match.hasMatch()) {
        return match.captured(1).trimmed();
    }
    return source.match(stem).captured();
}

}  // namespace

FileKind kind_of(const QString& name) {
    static const QHash<QString, FileKind> kinds{
        {"srt", FileKind::text},       {"ass", FileKind::text}, {"ssa", FileKind::text},
        {"vtt", FileKind::text},       {"zip", FileKind::pack}, {"7z", FileKind::closed_pack},
        {"rar", FileKind::closed_pack}};
    const auto dot = name.lastIndexOf(u'.');
    return dot < 0 ? FileKind::other : kinds.value(name.mid(dot + 1).toLower(), FileKind::other);
}

QString title_key(const QString& title) {
    static const QRegularExpression japanese_season(QStringLiteral("\\s*第?(\\d+)期$"));
    static const QRegularExpression ignored(QStringLiteral(R"([^\p{L}\p{N}]+)"),
                                            QRegularExpression::UseUnicodePropertiesOption);
    QString result =
        jiten::with_plain_season(title.normalized(QString::NormalizationForm_KC).simplified());
    result.replace(japanese_season, QStringLiteral(" \\1"));
    return result.toCaseFolded().remove(ignored);
}

QString without_year(const QString& title) {
    static const QRegularExpression year(QStringLiteral(R"(\s*[\[(](?:19|20)\d\d[)\]])"));
    return QString(title).remove(year).simplified();
}

QString year_of(const QString& path) {
    // In a file's name it may stand between dots; a folder "Anime 2023" only
    // sorts what is in it.
    static const QRegularExpression in_name(
        QStringLiteral(R"([\s._(\[]((?:19|20)\d\d)(?=[\s._)\]]|$))"));
    static const QRegularExpression in_folder(QStringLiteral(R"([\[(]((?:19|20)\d\d)[\])])"));
    const QString year = in_name.match(path.section(u'/', -1)).captured(1);
    if (!year.isEmpty()) {
        return year;
    }
    for (const auto& folder : folders_near(path)) {
        if (const auto match = in_folder.match(folder); match.hasMatch()) {
            return match.captured(1);
        }
    }
    return {};
}

FileFacts facts_of(const QString& name) {
    const QString folder = name.left(name.lastIndexOf(u'/') + 1);
    const QString file = name.mid(folder.size());
    const QString stem = without_language(without_extension(file));
    const auto season = season_of(folder + stem);
    // A folder is only asked for a title when there is one.
    const QString title = jiten::media_title(folder + stem + QStringLiteral(".srt")).title;
    return {
        .title = without_season(title, season),
        .episodes = episodes_of(file),
        .season = season,
        .year = year_of(folder + stem),
        .extra = extra_of(folder + stem),
        .languages = languages_of(file),
        .partial = is_partial(without_extension(file)),
        .tags = tags_of(folder + stem),
        // Every folder is one of the pack's.
        .unclear = number_unclear(stem) ||
            any_unclear(folder.split(u'/', Qt::SkipEmptyParts), without_season(title, season)),
        .release = release_of(file),
        .folder = folder,
    };
}

SeasonFile season_file(const QString& name, const QString& pack) {
    SeasonFile file{
        .name = name, .pack = pack, .facts = facts_of(name_in_pack(pack, name)), .release = {}};
    file.release = pack.isEmpty() ? file.facts.release : pack;
    if (!pack.isEmpty()) {
        file.facts.folder = name.left(name.lastIndexOf(u'/') + 1);
    }
    return file;
}

QString numbering_of(const SeasonFile& file, const QString& release) {
    return file.facts.season_around
        ? QStringLiteral("%1/%2/%3/%4")
              .arg(file.pack, QString::number(file.source),
                   QString::number(file.facts.season.value_or(0)), file.facts.extra)
        : release;
}

bool may_begin(const SeasonFile& file) {
    // "00" is a notice or a special, after which a count may begin anywhere.
    return file.facts.episodes && (!file.facts.season_around || file.facts.episodes->first > 0);
}

QString name_in_pack(const QString& pack, const QString& name) {
    return pack.isEmpty() ? name : pack.left(pack.lastIndexOf(u'.')) + u'/' + name;
}

Wanted wanted_for(const QString& video_path, const QString& language) {
    const auto dot = video_path.lastIndexOf(u'.');
    const QString path = dot > video_path.lastIndexOf(u'/') ? video_path.left(dot) : video_path;
    const auto video = jiten::media_title(video_path);
    const QString half = half_episode(path.mid(path.lastIndexOf(u'/') + 1));
    auto season = season_of(path);
    if (!season) {
        season = number_at_end(video.title);
    }
    return {
        .episode = half.isEmpty() ? video.episode : std::nullopt,
        .season = season,
        .year = year_of(path),
        .extra = extra_of(path),
        .tags = tags_of(path.section(u'/', -2)),
        .unclear = number_unclear(path.section(u'/', -1)) ||
            any_unclear(folders_near(path), without_season(video.title, season)),
        .titles = {title_key(without_season(video.title, season))},
        .entry_fits = false,
        .shared_titles = {},
        .language = language,
        .release = {},
    };
}

QString season_title(const QString& video_path) {
    const QString title = jiten::media_title(video_path).title;
    const int season = wanted_for(video_path, {}).season.value_or(1);
    const QString number = u' ' + QString::number(season);
    return title.isEmpty() || season < 2 || stated_season(title) || title.endsWith(number)
        ? title
        : title + number;
}

void know_entry(Wanted& wanted, const QStringList& entry_names) {
    static const QRegularExpression later_part(
        QStringLiteral(R"(\b(?:II|III|IV|V|VI|Part\s*\d|\d(?:st|nd|rd|th)\s+(?:Part|Cour)|)"
                       R"(Cour\s*\d|Final)\b|第[2-9二三四五六七八九]\s*(?:部|クール)|後編|完結)"),
        kIgnoreCase);
    const QString own = wanted.titles.value(0);
    int season = wanted.season.value_or(1);
    const QString own_with_season = season > 1 ? own + QString::number(season) : own;
    bool named = false;
    bool later = false;
    QList<int> seasons;
    QStringList years;
    for (const auto& dated : entry_names) {
        const QString name = without_year(dated);
        if (const QString year = year_of(u' ' + dated); !year.isEmpty() && name != dated) {
            years.append(year);
        }
        const QString title =
            jiten::with_plain_season(name.normalized(QString::NormalizationForm_KC).simplified());
        auto stated = stated_season(name);
        if (!stated) {
            stated = number_at_end(title);
        }
        if (stated) {
            seasons.append(*stated);
        }
        const QString key = title_key(name);
        named = named || (!key.isEmpty() && key == own_with_season);
        later = later || later_part.match(name).hasMatch();
        const QString number = QString::number(stated.value_or(1));
        const QString base =
            stated && *stated > 1 && key.endsWith(number) ? key.chopped(number.size()) : key;
        if (!base.isEmpty() && !wanted.titles.contains(base)) {
            wanted.titles.append(base);
        }
    }
    if (named && !wanted.season && !seasons.isEmpty() &&
        std::ranges::count(seasons, seasons.first()) == seasons.size()) {
        season = seasons.first();
        wanted.season = season;
    }
    if (!wanted.year.isEmpty() && !years.isEmpty() && !years.contains(wanted.year)) {
        wanted.unclear = true;
    }
    const bool same_season = seasons.isEmpty()
        ? season == 1
        : std::ranges::all_of(seasons, [season](int stated) { return stated == season; });
    wanted.entry_fits = named || (same_season && !later);
}

bool of_another_season(const FileFacts& file, const Wanted& wanted) {
    return file.season && *file.season != wanted.season.value_or(1);
}

LanguageFit language_fit(const FileFacts& file, const QString& language) {
    if (file.languages.isEmpty()) {
        return LanguageFit::not_stated;
    }
    if (!file.languages.contains(language)) {
        return LanguageFit::another;
    }
    return file.languages.size() == 1 ? LanguageFit::alone : LanguageFit::among_others;
}

bool certain_for(const FileFacts& file, const Wanted& wanted, int lowest_of_release) {
    const bool right_episode = wanted.episode
        ? file.episodes && file.episodes->single() && file.episodes->first == *wanted.episode
        : !file.episodes;
    if (file.unclear || wanted.unclear || file.tags != wanted.tags) {
        return false;
    }
    if (!right_episode || file.extra != wanted.extra || file.partial ||
        of_another_season(file, wanted) ||
        language_fit(file, wanted.language) != LanguageFit::alone ||
        (!file.year.isEmpty() && !wanted.year.isEmpty() && file.year != wanted.year)) {
        return false;
    }
    const int season = wanted.season.value_or(1);
    if (file.season_around && season > 1 && lowest_of_release > 1) {
        return false;
    }
    const QString title = title_key(file.title);
    const bool may_be_another = !wanted.shared_titles.isEmpty() &&
        (title.isEmpty() || wanted.shared_titles.contains(title));
    if (may_be_another && (file.year.isEmpty() || file.year != wanted.year)) {
        return false;
    }
    // "Title 2 - 05" of the second season states it in its title.
    const bool titled_with_season =
        season > 1 && std::ranges::any_of(wanted.titles, [&](const QString& known) {
            return title == known + QString::number(season);
        });
    if (!title.isEmpty() && !titled_with_season && !wanted.titles.contains(title)) {
        return false;
    }
    return file.season || titled_with_season ||
        (wanted.entry_fits && (season == 1 || lowest_of_release <= 1));
}

Matched match_files(const QList<SeasonFile>& files, const Wanted& wanted) {
    const auto text = text_files(files);
    if (text.isEmpty()) {
        return {};
    }
    const auto facts = [&files](qsizetype index) -> const FileFacts& {
        return files.at(index).facts;
    };
    const bool numbered = std::ranges::any_of(
        text, [&facts](qsizetype index) { return facts(index).episodes.has_value(); });
    Matched result{Match::all, text};
    if (wanted.episode && numbered) {
        result.match = Match::exact;
        result.files.removeIf([&](qsizetype index) {
            return !facts(index).episodes || !facts(index).episodes->contains(*wanted.episode);
        });
        if (result.files.isEmpty()) {
            return {Match::conflict, {}};
        }
    }
    const auto rank = [&](qsizetype index) {
        const FileFacts& file = facts(index);
        return std::tuple(of_another_season(file, wanted) || file.extra != wanted.extra,
                          wanted.episode && file.episodes && !file.episodes->single(), file.lesser,
                          wanted.season && !file.season, language_fit(file, wanted.language),
                          wanted.release.isEmpty() || file.release != wanted.release);
    };
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::ranges::stable_sort(result.files, [&](qsizetype left, qsizetype right) {
        const auto left_rank = rank(left);
        const auto right_rank = rank(right);
        return left_rank != right_rank
            ? left_rank < right_rank
            : collator.compare(files.at(left).name, files.at(right).name) < 0;
    });
    return result;
}

Matched match_files(const QStringList& names, const Wanted& wanted) {
    return match_files(files_of(names), wanted);
}

std::optional<qsizetype> suggested_file(const QList<SeasonFile>& files, const Matched& matched,
                                        const Wanted& wanted) {
    if (matched.match != Match::exact && (matched.match != Match::all || wanted.episode)) {
        return std::nullopt;
    }
    QHash<QString, int> lowest;
    for (const auto index : text_files(files)) {
        const SeasonFile& file = files.at(index);
        if (may_begin(file)) {
            const int first = file.facts.episodes->first;
            int& known = *lowest.tryEmplace(numbering_of(file, file.facts.release), first).iterator;
            known = std::min(known, first);
        }
    }
    // Only the folders of one pack are other seasons or releases of each other.
    const auto folder_clear = [&](qsizetype chosen) {
        QStringList folders;
        QStringList folders_of_season;
        for (const auto index : matched.files) {
            const FileFacts& file = files.at(index).facts;
            if (files.at(index).pack != files.at(chosen).pack || file.extra != wanted.extra) {
                continue;
            }
            folders.append(file.folder);
            if (wanted.season && file.season == wanted.season) {
                folders_of_season.append(file.folder);
            }
        }
        folders.removeDuplicates();
        folders_of_season.removeDuplicates();
        return folders.size() <= 1 ||
            folders_of_season == QStringList{files.at(chosen).facts.folder};
    };
    for (const auto index : matched.files) {
        const FileFacts& file = files.at(index).facts;
        if (certain_for(file, wanted,
                        lowest.value(numbering_of(files.at(index), file.release), 1)) &&
            folder_clear(index)) {
            return index;
        }
    }
    return std::nullopt;
}

std::optional<qsizetype> suggested_file(const QStringList& names, const Matched& matched,
                                        const Wanted& wanted) {
    return suggested_file(files_of(names), matched, wanted);
}

bool numbering_unclear(const QStringList& names) {
    QMap<QString, int> lowest;
    const auto files = files_of(names);
    for (const auto index : text_files(files)) {
        const FileFacts& file = files.at(index).facts;
        if (!file.extra.isEmpty()) {
            continue;
        }
        if (!file.episodes || !file.episodes->single()) {
            return true;
        }
        const int first = file.episodes->first;
        const QString release = file.release + file.languages.join(u' ');
        lowest[release] = std::min(lowest.value(release, first), first);
    }
    return std::ranges::any_of(lowest, [](int episode) { return episode > 1; });
}

}  // namespace niratan::subtitles
