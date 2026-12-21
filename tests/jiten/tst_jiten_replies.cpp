// SPDX-License-Identifier: GPL-3.0-or-later
//
// Guessing a work from a file name, and reading Jiten's replies. The replies
// are cut-down real ones.

#include "services/jiten/jiten_models.h"
#include "services/jiten/media_title.h"

#include <QTest>

using namespace niratan::jiten;

class JitenRepliesTest : public QObject {
    Q_OBJECT

   private slots:
    void media_title_from_common_names_data() {
        QTest::addColumn<QString>("path");
        QTest::addColumn<QString>("title");
        QTest::addColumn<int>("episode");
        QTest::newRow("dash number") << "/v/[Group] Shirokuma Cafe - 02 [1080p CR WEBRip AAC].mkv"
                                     << "Shirokuma Cafe" << 2;
        QTest::newRow("bracketed number")
            << "/v/[A&B] Sono Hito Desu [05][Ma10p_1080p][x265_flac].mkv" << "Sono Hito Desu" << 5;
        QTest::newRow("bracketed title") << "/v/[Gekijouban Soushuuhen][01][JPN][BDRIP][1080P].mkv"
                                         << "Gekijouban Soushuuhen" << 1;
        QTest::newRow("year") << "/v/[Group] Air (2005) - 01 [D1DF5AE7].mkv" << "Air" << 1;
        QTest::newRow("first season") << "/v/[Group] K-On! S1 [04][1080p].mkv" << "K-On!" << 4;
        QTest::newRow("scene") << "/v/Midnight.Diner.S01E03.1080p.NF.WEB-DL.x264.mkv"
                               << "Midnight Diner" << 3;
        QTest::newRow("scene later season")
            << "/v/Midnight.Diner.S02E10.1080p.mkv" << "Midnight Diner 2" << 10;
        QTest::newRow("season before a number")
            << "/v/[Group] Mushoku Tensei S2 - 13 [1080p].mkv" << "Mushoku Tensei 2" << 13;
        QTest::newRow("season as a word")
            << "/v/Takagi-san 2nd Season - 03.mkv" << "Takagi-san 2" << 3;
        QTest::newRow("season and episode as words")
            << "/v/Takagi-san Season 2 Episode 5.mkv" << "Takagi-san 2" << 5;
        QTest::newRow("season as a bare number")
            << "/v/[Group] Takagi-san 2 - 03 [1080p].mkv" << "Takagi-san 2" << 3;
        QTest::newRow("second release")
            << "/v/[Group] Bocchi the Rock! - 01v2 [1080p].mkv" << "Bocchi the Rock!" << 1;
        QTest::newRow("scene with a group")
            << "/v/[Group] Kaguya-sama wa Kokurasetai S03E05 [1080p].mkv"
            << "Kaguya-sama wa Kokurasetai 3" << 5;
        QTest::newRow("four digits")
            << "/v/[Group] One Piece - 1071 [1080p].mkv" << "One Piece" << 1071;
        QTest::newRow("title that is a number") << "/v/Anime/86 - 05.mkv" << "86" << 5;
        QTest::newRow("film") << "/v/The Cat Returns 2002 BluRay 1080p x264 FLAC.mkv"
                              << "The Cat Returns" << -1;
        QTest::newRow("number in a folder")
            << "/v/[Group] Horimiya [1080p]/07.mkv" << "Horimiya" << 7;
        QTest::newRow("number in a season's folder")
            << "/v/[Group] Takagi-san Season 2 [1080p]/03.mkv" << "Takagi-san 2" << 3;
        QTest::newRow("folder of the season alone")
            << "/v/Takagi-san/Season 2/03.mkv" << "Takagi-san 2" << 3;
        QTest::newRow("season and number in a folder")
            << "/v/Takagi-san/S02E03.mkv" << "Takagi-san 2" << 3;
        QTest::newRow("folder of a batch")
            << "/v/[Group] Horimiya 01-13 [1080p]/07.mkv" << "Horimiya" << 7;
        QTest::newRow("japanese") << "/v/夏目友人帳 第1期 - 12.mkv" << "夏目友人帳" << 12;
        QTest::newRow("japanese later season")
            << "/v/からかい上手の高木さん 第2期 - 03.mkv" << "からかい上手の高木さん 第2期" << 3;
        QTest::newRow("japanese numerals") << "/v/からかい上手の高木さん 第二期 第03話.mkv"
                                           << "からかい上手の高木さん 第2期" << 3;
    }

    void media_title_from_common_names() {
        QFETCH(QString, path);
        QFETCH(QString, title);
        QFETCH(int, episode);
        const MediaTitle result = media_title(path);
        QCOMPARE(result.title, title);
        QCOMPARE(result.episode.value_or(-1), episode);
    }

    void series_survives_trimming_and_finds_its_episode() {
        const auto reply = QJsonDocument::fromJson(R"({"totalItems":3,"data":{"parentDeck":null,
            "mainDeck":{"deckId":9,"mediaType":2,"originalTitle":"作品","coverage":72.5,
                        "youngCoverage":8.25,"difficulty":1,"links":[1]},
            "subDecks":[{"deckId":10,"originalTitle":"Episode 1","coverage":70.5,"youngCoverage":0,
                         "difficulty":4},
                        {"deckId":12,"originalTitle":"Episode 3","coverage":90,"youngCoverage":20,
                         "difficulty":9}]}})");
        const auto series = parse_series(reply);
        QVERIFY(series.has_value());
        QCOMPARE(series->deck, (Deck{9, "作品", 80.75, 1}));
        QCOMPARE(series->episodes.at(1), (Deck{12, "Episode 3", 100, 4}));
        QCOMPARE(series->media_type, int(MediaType::drama));
        QCOMPARE(parse_series(trimmed(reply)), series);
        QVERIFY(!trimmed(reply).toJson().contains("links"));

        // Episode 2 is missing on Jiten, so its place must not stand in for it.
        QCOMPARE(episode_index(*series, 3), std::optional<qsizetype>(1));
        QVERIFY(!episode_index(*series, 2).has_value());
        // A reply saved before both of these were read lacks them.
        const auto older = parse_series(QJsonDocument::fromJson(
            R"({"data":{"mainDeck":{"deckId":9,"coverage":72.4},"subDecks":[]}})"));
        QVERIFY(older.has_value());
        QCOMPARE(older->media_type, 0);
        QVERIFY(!older->deck.coverage.has_value());
        // Jiten answers an unknown deck with empty data.
        QVERIFY(!parse_series(QJsonDocument::fromJson(R"({"data":null})")).has_value());
    }

    void words_are_plain_text_and_the_useful_ones_come_first() {
        const auto reply = QJsonDocument::fromJson(R"({"data":{"words":[
            {"mainReading":{"text":"理[り]不[ふ]尽[じん]","frequencyRank":3856},"occurrences":3,
             "definitions":[{"meanings":["unreasonable","absurd"]},{"meanings":["other"]}]},
            {"mainReading":{"text":"珍語","frequencyRank":0},"occurrences":3,"definitions":[]},
            {"mainReading":{"text":"取[と]り扱[あつか]い","frequencyRank":900},"occurrences":3,
             "definitions":[]},
            {"mainReading":{"text":"執[しっ]行[こう]","frequencyRank":15579},"occurrences":9,
             "definitions":[]}]}})");
        const auto words = parse_words(trimmed(reply));
        QVERIFY(words.has_value());
        QCOMPARE(words->first(), (Word{"理不尽", "りふじん", {"unreasonable", "absurd"}, 3, 3856}));
        QStringList order;
        for (const auto& word : words_to_learn(*words, 3)) {
            order.append(word.text + u'/' + word.reading);
        }
        QCOMPARE(order, (QStringList{"執行/しっこう", "取り扱い/とりあつかい", "理不尽/りふじん"}));
        QCOMPARE(words_to_learn(*words, 10).last().text, QStringLiteral("珍語"));
    }

    // Ordinary words often have one sense that is a suffix, counter or auxiliary.
    void only_words_that_never_teach_anything_are_left_out() {
        const auto reply = QJsonDocument::fromJson(R"({"data":{"words":[
            {"mainReading":{"text":"行[い]く"},"definitions":[{"pos":["v5k-s","vi"]},{"pos":["aux-v"]}]},
            {"mainReading":{"text":"手[て]"},"definitions":[{"pos":["n"]},{"pos":["ctr","n-suf"]}]},
            {"mainReading":{"text":"やっぱり"},"definitions":[{"pos":["adv"]}]},
            {"mainReading":{"text":"まさか"},"definitions":[{"pos":["adv"]},{"pos":["int"]}]},
            {"mainReading":{"text":"俺[おれ]"},"partsOfSpeech":["pronoun","male term or language"],
             "definitions":[{"pos":["pn"],"misc":["male"]}]},
            {"mainReading":{"text":"か"},"definitions":[{"pos":["prt"]},{"pos":["adv"]}]},
            {"mainReading":{"text":"だから"},"definitions":[{"pos":["conj"]},{"pos":["exp"]}]},
            {"mainReading":{"text":"です"},"definitions":[{"pos":["cop"]}]},
            {"mainReading":{"text":"ああ"},"definitions":[{"pos":["int"]}]},
            {"mainReading":{"text":"ユカリ"},"partsOfSpeech":["female name"],
             "definitions":[{"pos":null,"partsOfSpeech":["female name"]}]}]}})");
        for (const auto& saved : {reply, trimmed(reply)}) {
            const auto words = parse_words(saved);
            QVERIFY(words.has_value());
            QStringList rows;
            for (const auto& word : *words) {
                rows.append(word.text + u'/' + word.reading);
            }
            // Kana is not repeated as its own reading.
            QCOMPARE(rows, (QStringList{"行く/いく", "手/て", "やっぱり/", "まさか/"}));
        }
    }

    void titles_keep_only_what_has_subtitles() {
        const auto titles = parse_titles(QJsonDocument::fromJson(R"({"suggestions":[
            {"deckId":1,"originalTitle":"VN","romajiTitle":"","mediaType":7},
            {"deckId":2,"originalTitle":"アニメ","romajiTitle":"Anime","mediaType":1}],"totalCount":2})"));
        QVERIFY(titles.has_value());
        QCOMPARE(titles->size(), 1);
        QCOMPARE(titles->first(), (Title{2, "アニメ", "Anime", 1}));
        QVERIFY(!parse_titles(QJsonDocument::fromJson("[]")).has_value());
    }
};

QTEST_APPLESS_MAIN(JitenRepliesTest)
#include "tst_jiten_replies.moc"
