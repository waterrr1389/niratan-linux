// SPDX-License-Identifier: GPL-3.0-or-later
//
// Guessing a work from a file name, and reading Jiten's replies. The replies
// are cut-down real ones.

#include "services/jiten/jiten_models.h"
#include "services/jiten/book_title.h"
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

    // The names are Jiten's own, with the works each search brings along.
    void a_books_work_and_volume_come_from_its_title_data() {
        QTest::addColumn<QString>("title");
        QTest::addColumn<QStringList>("works");
        QTest::addColumn<int>("work");
        QTest::addColumn<double>("volume");
        const QStringList konosuba{
            "この素晴らしい世界に祝福を！ よりみち！", "この素晴らしい世界に祝福を!",
            "この素晴らしい世界に祝福を! スピンオフ この素晴らしい世界に爆焔を!",
            "この素晴らしい世界に祝福を!スピンオフ 続・この素晴らしい世界に爆焔を! "
            "我ら、めぐみん盗賊団"};
        const QStringList classroom{"ようこそ実力至上主義の教室へ",
                                    "ようこそ実力至上主義の教室へ　２年生編"};
        const QStringList wolf{"狼と香辛料"};
        QTest::newRow("shop's notes")
            << "義妹生活【電子特典付き】 (MF文庫J)" << QStringList{"義妹生活"} << 0 << 0.0;
        QTest::newRow("wide digit")
            << "義妹生活２【電子特典付き】 (MF文庫J)" << QStringList{"義妹生活"} << 0 << 2.0;
        QTest::newRow("subtitle") << "この素晴らしい世界に祝福を！　あぁ、駄女神さま" << konosuba
                                  << 1 << 0.0;
        QTest::newRow("volume before a subtitle")
            << "この素晴らしい世界に祝福を！１２　女騎士のララバイ" << konosuba << 1 << 12.0;
        QTest::newRow("spin-off") << "この素晴らしい世界に祝福を！スピンオフ　この素晴らしい世界に"
                                     "爆焔を！　めぐみんのターン"
                                  << konosuba << 2 << 0.0;
        QTest::newRow("half a volume")
            << "ようこそ実力至上主義の教室へ 4.5 (MF文庫J)" << classroom << 0 << 4.5;
        QTest::newRow("a number in the name")
            << "ようこそ実力至上主義の教室へ 2年生編 3" << classroom << 1 << 3.0;
        QTest::newRow("a number in the name of an unknown part")
            << "ようこそ実力至上主義の教室へ 1年生編" << classroom << 0 << 0.0;
        QTest::newRow("roman") << "狼と香辛料Ⅱ" << wolf << 0 << 2.0;
        QTest::newRow("roman four") << "狼と香辛料 XIV" << wolf << 0 << 14.0;
        QTest::newRow("parentheses") << "狼と香辛料（３）" << wolf << 0 << 3.0;
        QTest::newRow("kanji") << "狼と香辛料　第十二巻" << wolf << 0 << 12.0;
        QTest::newRow("half") << "狼と香辛料（下）" << wolf << 0 << 2.0;
        QTest::newRow("episode") << "86―エイティシックス―Ep.2 ―ラン・スルー・ザ・バトルフロント―"
                                 << QStringList{"86―エイティシックス―"} << 0 << 2.0;
        const QStringList sister{"義妹生活"};
        const QStringList world{"新世界より"};
        QTest::newRow("bare kanji") << "わたしの幸せな結婚 二 (富士見L文庫)"
                                    << QStringList{"わたしの幸せな結婚"} << 0 << 2.0;
        QTest::newRow("kanji without a space") << "義妹生活第三巻" << sister << 0 << 3.0;
        QTest::newRow("volume in parentheses") << "義妹生活(第3巻)" << sister << 0 << 3.0;
        QTest::newRow("half a volume in parentheses") << "義妹生活(4.5)" << sister << 0 << 4.5;
        QTest::newRow("shop's brackets") << "義妹生活【3】" << sister << 0 << 3.0;
        QTest::newRow("roman after a mark")
            << "りゅうおうのおしごと！Ⅱ" << QStringList{"りゅうおうのおしごと!"} << 0 << 2.0;
        QTest::newRow("middle") << "新世界より(中)" << world << 0 << 2.0;
        QTest::newRow("angle brackets") << "新世界より〈下〉" << world << 0 << 2.0;
        QTest::newRow("a word that starts with a numeral")
            << "義妹生活 二人の夏" << sister << 0 << 0.0;
        QTest::newRow("a word that starts with a part") << "新世界より 上京" << world << 0 << 0.0;
        QTest::newRow("edition") << "十角館の殺人〈新装改訂版〉" << QStringList{"十角館の殺人"} << 0
                                 << 0.0;
        QTest::newRow("edition and part")
            << "時計館の殺人<新装改訂版>(下)" << QStringList{"時計館の殺人"} << 0 << 2.0;
        QTest::newRow("another dash")
            << "86─エイティシックス─Ep.2" << QStringList{"86―エイティシックス―"} << 0 << 2.0;
        QTest::newRow("another word before a part")
            << "火花散る(下)" << QStringList{"火花"} << -1 << 2.0;
        QTest::newRow("another word") << "火花散る" << QStringList{"火花"} << -1 << 0.0;
        QTest::newRow("another number") << "作品20" << QStringList{"作品2"} << -1 << 0.0;
    }

    void a_books_work_and_volume_come_from_its_title() {
        QFETCH(QString, title);
        QFETCH(QStringList, works);
        QFETCH(int, work);
        QFETCH(double, volume);
        QList<Title> titles;
        for (const QString& name : works) {
            titles.append({.id = 1, .name = name, .romaji = {}, .media_type = 4});
        }
        const QString plain = plain_book_title(title);
        const auto match = matching_book(plain, titles);
        QCOMPARE(int(match.value_or(-1)), work);
        QCOMPARE(book_volume(plain, match ? works.at(*match) : QString()).value_or(0), volume);
        if (match) {
            // One of the searches is a beginning Jiten finds the work by.
            QVERIFY(std::ranges::any_of(book_searches(plain), [&](const QString& search) {
                return matching_book(works.at(*match), {Title{1, search, {}, 4}}).has_value();
            }));
        }
    }

    void a_volume_is_told_from_the_works_count_and_from_a_similar_name() {
        QCOMPARE(book_volume("新世界より(下)", "新世界より", 3), std::optional(3.0));
        QCOMPARE(book_volume("新世界より(中)", "新世界より", 3), std::optional(2.0));
        QCOMPARE(book_volume("新世界より(下)", "新世界より", 2), std::optional(2.0));
        // The user chose the work, whose name the title only begins like.
        QCOMPARE(book_volume("キノの旅II the Beautiful World", "キノの旅-the Beautiful World-"),
                 std::optional(2.0));
    }

    void a_part_is_told_from_a_volume() {
        const QString work = "本好きの下剋上 ~司書になるためには手段を選んでいられません~";
        QVERIFY(names_part("本好きの下剋上～司書になるためには手段を選んでいられません～"
                           "第四部「貴族院の自称図書委員II」",
                           work));
        QVERIFY(!names_part("新世界より 第三巻", "新世界より"));
        // The part belongs to the work's own name.
        QVERIFY(!names_part("戦記 第二部 3", "戦記 第二部"));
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
        // "Volume 4.5" is not volume 5.
        const Series volumes{.deck = {},
                             .episodes = {{1, "Volume 4.5", {}, 0}, {2, "Volume 5", {}, 0}}};
        QCOMPARE(episode_index(volumes, 5), std::optional<qsizetype>(1));
        QCOMPARE(episode_index(volumes, 4.5), std::optional<qsizetype>(0));
        // Nor is it the fourth of volumes without numbers.
        const Series unnumbered{.deck = {}, .episodes = QList<Deck>(6, Deck{1, "番外", {}, 0})};
        QCOMPARE(episode_index(unnumbered, 4), std::optional<qsizetype>(3));
        QVERIFY(!episode_index(unnumbered, 4.5).has_value());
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

    // Jiten annotates letters, the ヵ of a counter and marks as it does kanji.
    void a_reading_also_follows_what_is_not_kanji() {
        const auto words = parse_words(QJsonDocument::fromJson(R"({"data":{"words":[
            {"mainReading":{"text":"Ｔ[ティー]シャツ"},"definitions":[]},
            {"mainReading":{"text":"一[いっ]ヵ[か]月[げつ]"},"definitions":[]},
            {"mainReading":{"text":"〃[おなじ]"},"definitions":[]}]}})"));
        QVERIFY(words.has_value());
        QStringList read;
        for (const auto& word : *words) {
            read.append(word.text + u'/' + word.reading);
        }
        QCOMPARE(read, (QStringList{"Ｔシャツ/ティーシャツ", "一ヵ月/いっかげつ", "〃/おなじ"}));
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
            {"mainReading":{"text":"でもない"},"definitions":[{"pos":["exp","adj-i"]}]},
            {"mainReading":{"text":"気[き]になる"},"definitions":[{"pos":["exp","v5r"]}]},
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
            QCOMPARE(
                rows,
                (QStringList{"行く/いく", "手/て", "やっぱり/", "まさか/", "気になる/きになる"}));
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
