// SPDX-License-Identifier: GPL-3.0-or-later
//
// What Niratan reads from jiten.moe's replies. Jiten calls a work, and each of
// its episodes, a deck. A book's volumes are episodes here as well.
//
// The parsers return nullopt for a reply of another shape. trimmed() reduces a
// reply to the members they read, so a saved one stays small and still parses.

#pragma once

#include <QJsonDocument>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace niratan::jiten {

enum class MediaType { anime = 1, drama = 2, movie = 3, novel = 4, nonfiction = 5, web_novel = 8 };

struct Title {
    int id = 0;
    QString name;
    QString romaji;
    int media_type = 0;

    bool operator==(const Title&) const = default;
};

struct Deck {
    int id = 0;
    QString name;
    // The share of the running text made up of words the account knows or is
    // learning, 0 to 100; nullopt when the reply does not say.
    std::optional<double> coverage;
    // 0 (Beginner) to 4 (Expert).
    int difficulty = 0;

    bool operator==(const Deck&) const = default;
};

struct Series {
    Deck deck;
    QList<Deck> episodes;
    // A MediaType, 0 when the reply does not say.
    int media_type = 0;

    bool operator==(const Series&) const = default;
};

struct Word {
    QString text;
    // Empty for a word without kanji.
    QString reading;
    QStringList meanings;
    int occurrences = 0;
    // The rank over all of Jiten's works, 1 the most common.
    int rank = 0;

    bool operator==(const Word&) const = default;
};

// Only anime, drama and film titles, in the reply's order.
std::optional<QList<Title>> parse_titles(const QJsonDocument& reply);
// The works of a reply that lists one kind of work.
std::optional<QList<Title>> parse_works(const QJsonDocument& reply);
std::optional<Series> parse_series(const QJsonDocument& reply);
// Leaves out words that teach little: those that are only ever an affix,
// counter, number, pronoun, particle, auxiliary, conjunction, interjection or
// fixed expression, names, and single kana.
std::optional<QList<Word>> parse_words(const QJsonDocument& reply);
// The number of words the account knows or is learning.
std::optional<int> parse_known_words(const QJsonDocument& reply);

QJsonDocument trimmed(const QJsonDocument& reply);

// Jiten sends a work's episodes in pages. Adds the episodes of `page` to
// `series`, which takes the whole first page when it is still empty.
void append_episodes(QJsonDocument& series, const QJsonDocument& page);
// Where the page after `page` begins; nullopt for the last one.
std::optional<int> next_page(const QJsonDocument& page);

// The episode's index in the series, by the number its name ends in, or by its
// place when the names carry none. A volume may be numbered 4.5.
std::optional<qsizetype> episode_index(const Series& series, double episode);

// The `limit` words that help most with the work: those it uses most often, and
// among equals the more common ones.
QList<Word> words_to_learn(QList<Word> words, qsizetype limit);

}  // namespace niratan::jiten
