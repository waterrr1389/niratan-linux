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
QStringList languages_of_suffix(const QString& stem) {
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
    while (!languages_of_suffix(stem).isEmpty()) {
        stem.truncate(stem.lastIndexOf(u'.'));
    }
    return stem;
}

// Lower is better.
int language_rank(const QString& name, const QString& language) {
    const auto languages = languages_of(name);
    if (languages.isEmpty()) {
        return 2;
    }
    if (!languages.contains(language)) {
        return 3;
    }
    return languages.size() == 1 ? 0 : 1;
}

bool of_another_season(const QString& name, const Wanted& wanted) {
    const auto season = season_of(name);
    return season && wanted.season && season != wanted.season;
}

QList<qsizetype> text_files(const QStringList& names) {
    QList<qsizetype> result;
    for (qsizetype index = 0; index < names.size(); ++index) {
        if (kind_of(names.at(index)) == FileKind::text) {
            result.append(index);
        }
    }
    return result;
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

std::optional<int> season_of(const QString& name) {
    static const QRegularExpression season(QStringLiteral(R"((?<![a-z0-9])S(\d{1,2})[\s._-]*E\d)"),
                                           kIgnoreCase);
    const auto match = season.match(name);
    return match.hasMatch() ? std::optional(match.captured(1).toInt()) : std::nullopt;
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
    QStringList result = languages_of_suffix(stem);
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

bool is_marked(const QString& name, const QString& language) {
    return languages_of(name) == QStringList{language};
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

Matched match_files(const QStringList& names, const Wanted& wanted) {
    const auto text = text_files(names);
    if (text.isEmpty()) {
        return {};
    }
    QList<std::optional<EpisodeRange>> episodes(names.size());
    bool numbered = false;
    for (const auto index : text) {
        episodes[index] = episodes_of(names.at(index));
        numbered = numbered || episodes[index].has_value();
    }
    Matched result{Match::all, text};
    if (wanted.episode && numbered) {
        result.match = Match::exact;
        result.files.removeIf([&](qsizetype index) {
            return !episodes[index] || !episodes[index]->contains(*wanted.episode);
        });
        if (result.files.isEmpty()) {
            return {Match::conflict, {}};
        }
    }
    const auto rank = [&](qsizetype index) {
        const QString& name = names.at(index);
        const bool several =
            wanted.episode && episodes[index] && episodes[index]->first != episodes[index]->last;
        return std::tuple(of_another_season(name, wanted), several,
                          language_rank(name, wanted.language),
                          wanted.release.isEmpty() || release_of(name) != wanted.release);
    };
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::ranges::stable_sort(result.files, [&](qsizetype left, qsizetype right) {
        const auto left_rank = rank(left);
        const auto right_rank = rank(right);
        return left_rank != right_rank ? left_rank < right_rank
                                       : collator.compare(names.at(left), names.at(right)) < 0;
    });
    return result;
}

std::optional<qsizetype> suggested_file(const QStringList& names, const Matched& matched,
                                        const Wanted& wanted) {
    if (matched.match != Match::exact && (matched.match != Match::all || wanted.episode)) {
        return std::nullopt;
    }
    for (const auto index : matched.files) {
        const QString& name = names.at(index);
        const auto episodes = episodes_of(name);
        const bool right_episode =
            wanted.episode ? episodes && episodes->first == episodes->last : !episodes;
        if (right_episode && is_marked(name, wanted.language) && !of_another_season(name, wanted)) {
            return index;
        }
    }
    return std::nullopt;
}

bool numbering_unclear(const QStringList& names) {
    QMap<QString, int> first;
    for (const auto index : text_files(names)) {
        const QString& name = names.at(index);
        const auto episodes = episodes_of(name);
        if (!episodes || episodes->first != episodes->last) {
            return true;
        }
        const QString release = release_of(name) + languages_of(name).join(u' ');
        first[release] = std::min(first.value(release, episodes->first), episodes->first);
    }
    return std::ranges::any_of(first, [](int episode) { return episode > 1; });
}

}  // namespace niratan::subtitles
