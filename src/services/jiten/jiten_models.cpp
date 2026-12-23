// SPDX-License-Identifier: GPL-3.0-or-later

#include "jiten_models.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QChar>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace niratan::jiten {
namespace {

const auto kData = QStringLiteral("data");
const auto kEpisodes = QStringLiteral("subDecks");

// Jiten counts a word either as mature (mastered ones included) or as young,
// never as both, so the two shares add up. Each is rounded, so the sum can pass
// 100.
std::optional<double> parse_coverage(const QJsonObject& object) {
    const QJsonValue mature = object.value("coverage");
    const QJsonValue young = object.value("youngCoverage");
    if (!mature.isDouble() || !young.isDouble()) {
        return std::nullopt;
    }
    return std::clamp(mature.toDouble() + young.toDouble(), 0.0, 100.0);
}

Deck parse_deck(const QJsonObject& object) {
    return {.id = object.value("deckId").toInt(),
            .name = object.value("originalTitle").toString(),
            .coverage = parse_coverage(object),
            .difficulty = std::clamp(object.value("difficulty").toInt(), 0, 4)};
}

// "監[かん]視[し]する" is 監視する, read かんしする. A reading also follows
// letters (Ｔ[ティー]シャツ), a counter's kana (１[いっ]カ[か]月[げつ]) and kanji
// with their kana (候ふ[そうろう]). The kana are given as a range because the
// script properties also match marks such as 〃.
void split_reading(const QString& annotated, Word& word) {
    static const QRegularExpression note(QStringLiteral(R"(\[[^\]]*\])"));
    static const QRegularExpression ruby(QStringLiteral(
        R"((?:(?:[^\x{3001}\x{3040}-\x{30FF}\[\]]|[ヵヶ])+[\x{3040}-\x{30FF}]*|[カケ])\[([^\]]*)\])"));
    word.text = QString(annotated).remove(note);
    if (word.text != annotated) {
        word.reading = QString(annotated).replace(ruby, QStringLiteral("\\1"));
    }
}

Title parse_title(const QJsonObject& object) {
    return {.id = object.value("deckId").toInt(),
            .name = object.value("originalTitle").toString(),
            .romaji = object.value("romajiTitle").toString(),
            .media_type = object.value("mediaType").toInt()};
}

// The senses' own tags decide, as `partsOfSpeech` of the whole word mixes them
// with notes on usage: "pronoun, male term or language" is still a pronoun.
bool teaches_little(const QString& text, const QJsonArray& senses) {
    static const QSet<QString> function_words{"suf", "n-suf", "pref", "n-pref",  "ctr",
                                              "num", "pn",    "prt",  "aux",     "aux-v",
                                              "cop", "conj",  "int",  "aux-adj", "exp"};
    // か and も are particles, though a rare sense of each is an adverb.
    if (text.size() == 1 &&
        (text.front().script() == QChar::Script_Hiragana ||
         text.front().script() == QChar::Script_Katakana)) {
        return true;
    }
    if (senses.isEmpty()) {
        return false;
    }
    // An expression in kana alone is grammar, though the likes of でもない and
    // ことになる are tagged as adjectives and verbs too. 気になる is not.
    const bool kana = std::ranges::none_of(
        text, [](QChar letter) { return letter.script() == QChar::Script_Han; });
    // Names carry the member without any tag in it.
    return std::ranges::all_of(senses, [kana](const QJsonValue& sense) {
        const QJsonValue tags = sense.toObject().value("pos");
        if (kana && tags.toArray().contains(QStringLiteral("exp"))) {
            return true;
        }
        return !tags.isUndefined() &&
            std::ranges::all_of(tags.toArray(), [](const QJsonValue& tag) {
                return function_words.contains(tag.toString());
            });
    });
}

QJsonValue kept(const QJsonValue& value) {
    static const QSet<QString> members{
        kData,           "mainDeck",    kEpisodes,   "deckId",        "originalTitle", "coverage",
        "youngCoverage", "difficulty",  "mediaType", "words",         "mainReading",   "text",
        "pos",           "definitions", "meanings",  "frequencyRank", "occurrences"};
    if (value.isArray()) {
        QJsonArray result;
        for (const auto& item : value.toArray()) {
            result.append(kept(item));
        }
        return result;
    }
    if (!value.isObject()) {
        return value;
    }
    QJsonObject result;
    const QJsonObject object = value.toObject();
    for (auto member = object.begin(); member != object.end(); ++member) {
        if (members.contains(member.key())) {
            result.insert(member.key(), kept(member.value()));
        }
    }
    return result;
}

}  // namespace

std::optional<QList<Title>> parse_titles(const QJsonDocument& reply) {
    const QJsonValue suggestions = reply.object().value("suggestions");
    if (!suggestions.isArray()) {
        return std::nullopt;
    }
    QList<Title> titles;
    for (const auto& value : suggestions.toArray()) {
        Title title = parse_title(value.toObject());
        if (title.media_type >= int(MediaType::anime) &&
            title.media_type <= int(MediaType::movie)) {
            titles.append(std::move(title));
        }
    }
    return titles;
}

std::optional<QList<Title>> parse_works(const QJsonDocument& reply) {
    const QJsonValue works = reply.object().value(kData);
    if (!works.isArray()) {
        return std::nullopt;
    }
    QList<Title> titles;
    for (const auto& value : works.toArray()) {
        titles.append(parse_title(value.toObject()));
    }
    return titles;
}

std::optional<Series> parse_series(const QJsonDocument& reply) {
    const QJsonObject data = reply.object().value(kData).toObject();
    Series series{.deck = parse_deck(data.value("mainDeck").toObject()),
                  .episodes = {},
                  .media_type = data.value("mainDeck").toObject().value("mediaType").toInt()};
    if (series.deck.id == 0) {
        return std::nullopt;
    }
    for (const auto& value : data.value(kEpisodes).toArray()) {
        series.episodes.append(parse_deck(value.toObject()));
    }
    return series;
}

std::optional<QList<Word>> parse_words(const QJsonDocument& reply) {
    const QJsonValue values = reply.object().value(kData).toObject().value("words");
    if (!values.isArray()) {
        return std::nullopt;
    }
    QList<Word> words;
    for (const auto& value : values.toArray()) {
        const QJsonObject object = value.toObject();
        const QJsonObject form = object.value("mainReading").toObject();
        Word word;
        split_reading(form.value("text").toString(), word);
        const QJsonArray senses = object.value("definitions").toArray();
        if (word.text.isEmpty() || teaches_little(word.text, senses)) {
            continue;
        }
        word.occurrences = object.value("occurrences").toInt();
        word.rank = form.value("frequencyRank").toInt();
        for (const auto& meaning : senses.first().toObject().value("meanings").toArray()) {
            word.meanings.append(meaning.toString());
        }
        words.append(std::move(word));
    }
    return words;
}

std::optional<int> parse_known_words(const QJsonDocument& reply) {
    const QJsonObject object = reply.object();
    if (!object.value("mature").isDouble()) {
        return std::nullopt;
    }
    return object.value("mature").toInt() + object.value("mastered").toInt() +
        object.value("young").toInt();
}

QJsonDocument trimmed(const QJsonDocument& reply) {
    return QJsonDocument(kept(reply.object()).toObject());
}

void append_episodes(QJsonDocument& series, const QJsonDocument& page) {
    if (series.isEmpty()) {
        series = page;
        return;
    }
    QJsonObject root = series.object();
    QJsonObject data = root.value(kData).toObject();
    QJsonArray episodes = data.value(kEpisodes).toArray();
    for (const auto& episode : page.object().value(kData).toObject().value(kEpisodes).toArray()) {
        episodes.append(episode);
    }
    data.insert(kEpisodes, episodes);
    root.insert(kData, data);
    series.setObject(root);
}

std::optional<int> next_page(const QJsonDocument& page) {
    const QJsonObject root = page.object();
    const qsizetype received = root.value(kData).toObject().value(kEpisodes).toArray().size();
    const int next = root.value("currentOffset").toInt() + int(received);
    return received > 0 && next < root.value("totalItems").toInt() ? std::optional(next)
                                                                   : std::nullopt;
}

std::optional<qsizetype> episode_index(const Series& series, double episode) {
    static const QRegularExpression number(QStringLiteral(R"((\d+(?:\.\d+)?)$)"));
    bool numbered = false;
    for (qsizetype index = 0; index < series.episodes.size(); ++index) {
        const auto match = number.match(series.episodes.at(index).name);
        numbered = numbered || match.hasMatch();
        if (match.hasMatch() && match.captured(1).toDouble() == episode) {
            return index;
        }
    }
    if (!numbered && episode == std::floor(episode) && episode >= 1 &&
        episode <= double(series.episodes.size())) {
        return qsizetype(episode) - 1;
    }
    return std::nullopt;
}

QList<Word> words_to_learn(QList<Word> words, qsizetype limit) {
    const auto order = [](const Word& word) {
        // An unranked word is rarer than every ranked one.
        return std::pair(-word.occurrences,
                         word.rank > 0 ? word.rank : std::numeric_limits<int>::max());
    };
    std::ranges::stable_sort(words, {}, order);
    return words.first(std::min(limit, words.size()));
}

}  // namespace niratan::jiten
