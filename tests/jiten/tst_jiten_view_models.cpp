// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Jiten account and Words to Learn First against a local stand-in.

#include "jiten_stub.h"
#include "viewmodels/jiten/jiten_account_view_model.h"
#include "viewmodels/jiten/jiten_words_view_model.h"
#include "../viewmodels/data_root.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

#include "services/storage/app_roots.h"

using niratan::jiten::Account;
using niratan::jiten::Store;
using niratan::test::JitenStub;
using niratan::test::TempDataRoot;
using niratan::viewmodels::JitenAccountViewModel;
using niratan::viewmodels::JitenWordsViewModel;

namespace {

const auto kAmount = QStringLiteral("user/vocabulary/known-ids/amount");
const auto kSearch = QStringLiteral("media-deck/search-suggestions");

// A data root of its own and a filled stand-in, with `key` stored when given.
struct Fixture {
    TempDataRoot data;
    JitenStub stub;
    // Kept as main keeps it, so every view model asks the stand-in.
    std::shared_ptr<Account> account = Account::shared(stub.url());

    explicit Fixture(const QString& key = {}) {
        stub.replies = {
            {kAmount, R"({"mature":1100,"mastered":50,"young":9})"},
            {kSearch,
             R"({"suggestions":[{"deckId":5,"originalTitle":"しろくま","romajiTitle":"Shirokuma",
                       "mediaType":1},{"deckId":6,"originalTitle":"別","mediaType":2}]})"},
            {"media-deck/5/detail", R"({"data":{"mainDeck":{"deckId":5,"originalTitle":"しろくま",
             "mediaType":1,"coverage":70.8,"youngCoverage":8,"difficulty":1},"subDecks":[
             {"deckId":51,"originalTitle":"Episode 1","coverage":79.9,"youngCoverage":0,"difficulty":1},
             {"deckId":52,"originalTitle":"Episode 2","coverage":60.2,"youngCoverage":4.3,"difficulty":3}]}})"},
            {"media-deck/6/detail", R"({"data":{"mainDeck":{"deckId":6,"originalTitle":"別",
             "mediaType":2,"coverage":50,"youngCoverage":0,"difficulty":0},"subDecks":[]}})"},
            {"media-deck/51/vocabulary", R"({"data":{"words":[{"mainReading":{"text":"白[しろ]",
             "frequencyRank":5},"occurrences":2,"definitions":[]}]}})"},
            {"media-deck/52/vocabulary", R"({"data":{"words":[{"mainReading":{"text":"笹[ささ]",
             "frequencyRank":9},"occurrences":6,"definitions":[{"meanings":["bamboo grass"]}]}]}})"},
            {"media-deck/6/vocabulary", R"({"data":{"words":[]}})"},
        };
        if (!key.isEmpty()) {
            Store::at_app_roots().save_api_key(key);
        }
    }
};

QStringList texts(const JitenWordsViewModel& words) {
    QStringList result;
    for (const auto& word : words.words()) {
        result.append(word.toMap().value("text").toString());
    }
    return result;
}

// Moves the time a reply was saved into the past.
void age_saved_reply(const QString& name, int seconds) {
    QFile file(niratan::storage::cache_root() / "jiten" / (name.toStdString() + ".json"));
    QVERIFY(file.open(QIODevice::ReadOnly));
    QJsonObject saved = QJsonDocument::fromJson(file.readAll()).object();
    file.close();
    saved["savedAt"] = saved["savedAt"].toInteger() - seconds;
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(QJsonDocument(saved).toJson());
}

// A page that asks about `key` and is left before the answer, which the stub holds.
void leave_while_checking(JitenStub& stub, const QString& key) {
    const int asked = stub.count(kAmount);
    stub.held_path = kAmount;
    JitenAccountViewModel page;
    page.refresh();
    page.connectAccount(key);
    QTRY_COMPARE(stub.count(kAmount), asked + 1);
}

constexpr int kTwoDays = 2 * 24 * 60 * 60;

const auto kVideo = QStringLiteral("/v/[G] Shirokuma & Co+ - 02 [1080p].mkv");

}  // namespace

class JitenViewModelsTest : public QObject {
    Q_OBJECT

   private slots:
    void only_an_accepted_key_is_stored_privately() {
        Fixture fixture;
        JitenStub& stub = fixture.stub;
        JitenAccountViewModel account;
        account.connectAccount(QStringLiteral("ak_wrong"));
        QTRY_VERIFY(!account.busy());
        QVERIFY(!account.connected());
        QVERIFY(!account.error().isEmpty());
        QVERIFY(Store::at_app_roots().api_key().isEmpty());

        account.connectAccount(QStringLiteral(" ak_valid\n"));
        QTRY_VERIFY(!account.busy());
        QVERIFY(account.connected());
        QCOMPARE(account.known_words(), 1159);
        QCOMPARE(Store::at_app_roots().api_key(), QStringLiteral("ak_valid"));
        const QFile file(niratan::storage::data_root() / "jiten.json");
        QCOMPARE(file.permissions() & (QFile::ReadGroup | QFile::ReadOther), QFile::Permissions());

        // A key Jiten stops accepting asks for another one but stays stored.
        stub.valid_key = "ak_next";
        account.refresh();
        QTRY_VERIFY(!account.busy());
        QVERIFY(!account.connected());
        QVERIFY(!account.error().isEmpty());
        QCOMPARE(Store::at_app_roots().api_key(), QStringLiteral("ak_valid"));
        account.connectAccount(QStringLiteral("ak_next"));
        QTRY_VERIFY(account.connected());

        account.disconnectAccount();
        QVERIFY(!account.connected());
        QVERIFY(Store::at_app_roots().api_key().isEmpty());
    }

    // The page's view model goes with the page, the check does not.
    void a_key_accepted_after_leaving_is_saved() {
        Fixture fixture;
        leave_while_checking(fixture.stub, QStringLiteral("ak_valid"));
        fixture.stub.release();
        QTRY_COMPARE(Store::at_app_roots().api_key(), QStringLiteral("ak_valid"));
        JitenAccountViewModel page;
        QVERIFY(page.connected());
        QVERIFY(page.error().isEmpty());
    }

    void a_key_refused_after_leaving_shows_its_error() {
        Fixture fixture;
        JitenStub& stub = fixture.stub;
        leave_while_checking(stub, QStringLiteral("ak_wrong"));
        {
            JitenAccountViewModel page;
            page.refresh();
            QVERIFY(page.busy());
            stub.release();
            QTRY_VERIFY(!page.busy());
            QVERIFY(!page.error().isEmpty());
        }
        leave_while_checking(stub, QStringLiteral("ak_wrong"));
        stub.release();
        QTest::qWait(100);
        {
            JitenAccountViewModel page;
            page.refresh();
            QVERIFY(!page.busy());
            QVERIFY(!page.connected());
            QCOMPARE(
                page.error(),
                niratan::viewmodels::jiten_failure_text(niratan::jiten::Failure::unauthorized));
            QVERIFY(Store::at_app_roots().api_key().isEmpty());
        }
    }

    void a_newer_action_wins_over_an_older_reply() {
        Fixture fixture;
        JitenStub& stub = fixture.stub;
        stub.held_path = kAmount;
        {
            JitenAccountViewModel left;
            left.connectAccount(QStringLiteral("ak_valid"));
            QTRY_COMPARE(stub.count(kAmount), 1);
        }
        JitenAccountViewModel page;
        page.connectAccount(QStringLiteral("ak_wrong"));
        QTRY_COMPARE(stub.count(kAmount), 2);
        stub.release();
        QTRY_VERIFY(!page.busy());
        QTest::qWait(100);
        QVERIFY(!page.connected());
        QVERIFY(Store::at_app_roots().api_key().isEmpty());

        stub.held_path = kAmount;
        page.connectAccount(QStringLiteral("ak_valid"));
        QTRY_COMPARE(stub.count(kAmount), 3);
        page.disconnectAccount();
        stub.release();
        QTest::qWait(100);
        QVERIFY(!page.connected());
        QVERIFY(Store::at_app_roots().api_key().isEmpty());
    }

    void quitting_during_a_check_drops_it() {
        Fixture fixture;
        leave_while_checking(fixture.stub, QStringLiteral("ak_valid"));
        fixture.account.reset();
        fixture.stub.release();
        QTest::qWait(100);
        QVERIFY(Store::at_app_roots().api_key().isEmpty());
    }

    void a_video_opens_on_its_episode_and_is_saved_for_the_day() {
        Fixture fixture(QStringLiteral("ak_valid"));
        JitenStub& stub = fixture.stub;
        JitenWordsViewModel words(nullptr, stub.url());
        words.open(kVideo);
        QTRY_COMPARE(words.words().size(), 1);
        QCOMPARE(words.title(), QStringLiteral("しろくま"));
        QCOMPARE(words.episode_index(), 2);
        QCOMPARE(words.coverage(), 65);
        QCOMPARE(words.words().size(), 1);
        QCOMPARE(words.words().first().toMap().value("reading").toString(), QStringLiteral("ささ"));
        // The title arrives whole, "&" and "+" included.
        for (const auto& request : stub.requests) {
            QCOMPARE(request.key, QByteArray("ak_valid"));
            if (request.path == kSearch) {
                QCOMPARE(request.query.queryItemValue("query", QUrl::FullyDecoded),
                         QStringLiteral("Shirokuma & Co+"));
            }
        }

        const QString vocabulary = QStringLiteral("media-deck/52/vocabulary");
        // A new run shows it at once and asks Jiten nothing.
        const qsizetype asked = stub.requests.size();
        JitenWordsViewModel later(nullptr, stub.url());
        later.open(kVideo);
        QCOMPARE(later.state(), QStringLiteral("ready"));
        QVERIFY(!later.updating());
        QCOMPARE(later.words(), words.words());
        QCOMPARE(later.episode_index(), 2);
        QTest::qWait(50);
        QCOMPARE(stub.requests.size(), asked);
        words.refresh();
        QTRY_VERIFY(!words.updating());
        QCOMPARE(stub.count(vocabulary), 2);
        QVERIFY(words.saved_on().isEmpty());

        // The saved copy serves while the site is down.
        stub.status = 503;
        words.refresh();
        QVERIFY(words.updating());
        QTRY_VERIFY(!words.updating());
        QCOMPARE(words.state(), QStringLiteral("ready"));
        QCOMPARE(words.coverage(), 65);
        QVERIFY(!words.saved_on().isEmpty());
    }

    void a_chosen_title_is_remembered_for_the_series() {
        Fixture fixture(QStringLiteral("ak_valid"));
        JitenStub& stub = fixture.stub;
        JitenWordsViewModel words(nullptr, stub.url());
        words.open(kVideo);
        QTRY_COMPARE(words.state(), QStringLiteral("ready"));
        words.search(words.query());
        QTRY_COMPARE(words.state(), QStringLiteral("choosing"));
        words.chooseTitle(1);
        QTRY_COMPARE(words.state(), QStringLiteral("ready"));
        QCOMPARE(words.title(), QStringLiteral("別"));
        QCOMPARE(words.kind(), QStringLiteral("Drama"));
        QVERIFY(words.episodes().isEmpty());
        // A work without episodes misses none.
        QCOMPARE(words.missing_episode(), -1);

        JitenWordsViewModel later(nullptr, stub.url());
        later.open(QStringLiteral("/v/[G] Shirokuma & Co+ - 07 [1080p].mkv"));
        QTRY_COMPARE(later.state(), QStringLiteral("ready"));
        QCOMPARE(later.title(), QStringLiteral("別"));
    }

    // Jiten answers a refused key as an anonymous visitor, which would show as
    // knowing nothing.
    void a_replaced_key_asks_for_a_new_one() {
        Fixture fixture;
        JitenStub& stub = fixture.stub;
        JitenWordsViewModel words(nullptr, stub.url());
        words.open(kVideo);
        QCOMPARE(words.state(), QStringLiteral("needsKey"));
        QVERIFY(stub.requests.isEmpty());

        QVERIFY(Store::at_app_roots().save_api_key(QStringLiteral("ak_replaced")));
        words.open(kVideo);
        QTRY_COMPARE(words.state(), QStringLiteral("needsKey"));
        QVERIFY(!words.message().isEmpty());
        QCOMPARE(stub.count(kSearch), 0);
    }

    // Jiten lists the drama and the film of an anime under its name.
    void works_of_one_name_are_left_to_the_user() {
        Fixture fixture(QStringLiteral("ak_valid"));
        JitenStub& stub = fixture.stub;
        stub.replies[kSearch] = R"({"suggestions":[
            {"deckId":6,"originalTitle":"しろくま","mediaType":2},
            {"deckId":5,"originalTitle":"しろくま","mediaType":1}]})";
        JitenWordsViewModel words(nullptr, stub.url());
        words.open(kVideo);
        QTRY_COMPARE(words.state(), QStringLiteral("choosing"));
        QVERIFY(!words.can_cancel());
        QVERIFY(!Store::at_app_roots().remembered_title("Shirokuma & Co+").has_value());
        words.chooseTitle(1);
        QTRY_COMPARE(texts(words), QStringList{"笹"});
        QCOMPARE(words.kind(), QStringLiteral("Anime"));
        words.open(kVideo);
        QTRY_COMPARE(words.state(), QStringLiteral("ready"));
        QCOMPARE(stub.count(kSearch), 1);
    }

    void a_cancelled_search_returns_to_the_work() {
        Fixture fixture(QStringLiteral("ak_valid"));
        JitenStub& stub = fixture.stub;
        JitenWordsViewModel words(nullptr, stub.url());
        words.open(kVideo);
        QTRY_COMPARE(texts(words), QStringList{"笹"});
        const QString query = words.query();
        words.search(QStringLiteral("別"));
        QTRY_COMPARE(words.state(), QStringLiteral("choosing"));
        QVERIFY(words.can_cancel());
        words.cancelSearch();
        QCOMPARE(words.query(), query);
        QCOMPARE(words.state(), QStringLiteral("ready"));
        QVERIFY(!words.can_cancel());
        QCOMPARE(words.title(), QStringLiteral("しろくま"));
        QCOMPARE(texts(words), QStringList{"笹"});

        // A search that fails is the one tried again.
        stub.status = 503;
        words.search(QStringLiteral("別"));
        QTRY_COMPARE(words.state(), QStringLiteral("failed"));
        stub.status = 0;
        words.retry();
        QTRY_COMPARE(words.state(), QStringLiteral("choosing"));
    }

    void a_refused_key_ends_an_update_of_an_old_copy() {
        Fixture fixture(QStringLiteral("ak_valid"));
        JitenStub& stub = fixture.stub;
        JitenWordsViewModel words(nullptr, stub.url());
        words.open(kVideo);
        QTRY_COMPARE(texts(words), QStringList{"笹"});
        age_saved_reply("series-5", kTwoDays);
        age_saved_reply("words-2-52", kTwoDays);

        // The key was good when this model last asked.
        stub.valid_key = "ak_next";
        words.open(kVideo);
        QCOMPARE(words.state(), QStringLiteral("ready"));
        QVERIFY(words.updating());
        QCOMPARE(texts(words), QStringList{"笹"});
        QTRY_COMPARE(words.state(), QStringLiteral("needsKey"));
        QVERIFY(!words.message().isEmpty());
        QCOMPARE(stub.count("media-deck/5/detail"), 1);
    }

    void a_failure_with_nothing_saved_can_be_tried_again() {
        Fixture fixture(QStringLiteral("ak_valid"));
        JitenStub& stub = fixture.stub;
        stub.status = 503;
        JitenWordsViewModel words(nullptr, stub.url());
        words.open(kVideo);
        QTRY_COMPARE(words.state(), QStringLiteral("failed"));
        QVERIFY(!words.message().isEmpty());
        stub.status = 0;
        words.retry();
        QTRY_COMPARE(texts(words), QStringList{"笹"});
        QCOMPARE(words.episode_index(), 2);
    }

    void a_book_opens_on_its_volume_and_keeps_the_one_picked() {
        Fixture fixture(QStringLiteral("ak_valid"));
        JitenStub& stub = fixture.stub;
        const auto works = QStringLiteral("media-deck/get-media-decks");
        stub.replies[works] = R"({"data":[{"deckId":7,"originalTitle":"しろくま","mediaType":4}],
                                  "totalItems":1})";
        stub.replies["media-deck/7/detail"] =
            R"({"data":{"mainDeck":{"deckId":7,"originalTitle":"しろくま","mediaType":4,
             "coverage":60,"youngCoverage":1,"difficulty":2},"subDecks":[
             {"deckId":71,"originalTitle":"Volume 1","coverage":50,"youngCoverage":0,"difficulty":2},
             {"deckId":72,"originalTitle":"Volume 2","coverage":40,"youngCoverage":0,"difficulty":2}]}})";
        const auto none = R"({"data":{"words":[]}})";
        stub.replies["media-deck/71/vocabulary"] = none;
        stub.replies["media-deck/72/vocabulary"] = none;
        stub.replies["media-deck/7/vocabulary"] = none;
        // The video of the same name keeps its own work.
        Store::at_app_roots().remember_title("しろくま", 5, "しろくま");
        const auto open = [&](JitenWordsViewModel& words, const QString& title) {
            words.openBook(title);
            QTRY_COMPARE(words.state(), QStringLiteral("ready"));
        };
        JitenWordsViewModel words(nullptr, stub.url());
        open(words, QStringLiteral("しろくま２【特典】 (文庫)"));
        QCOMPARE(words.kind(), QStringLiteral("Novel"));
        QCOMPARE(words.episode_index(), 2);
        QCOMPARE(words.page_url(), QStringLiteral("https://jiten.moe/decks/media/72/detail"));
        QCOMPARE(Store::at_app_roots().remembered_title("しろくま"), std::optional(5));

        // Without a number it is the first volume, until the user knows better.
        open(words, QStringLiteral("しろくま　はじまりの冬"));
        QCOMPARE(words.episode_index(), 1);
        words.chooseEpisode(2);
        QTRY_VERIFY(!words.updating());
        JitenWordsViewModel later(nullptr, stub.url());
        open(later, QStringLiteral("しろくま　はじまりの冬"));
        QCOMPARE(later.episode_index(), 2);

        // Which volume a part's second one is cannot be told, so none is shown.
        open(words, QStringLiteral("しろくま 第二部「冬の旅II」"));
        QCOMPARE(words.episode_index(), 0);
        QCOMPARE(words.missing_episode(), -1.0);

        // Choosing the same work again keeps the volume.
        later.search(QStringLiteral("しろくま"));
        QTRY_COMPARE(later.state(), QStringLiteral("choosing"));
        later.chooseTitle(0);
        QTRY_COMPARE(later.state(), QStringLiteral("ready"));
        open(later, QStringLiteral("しろくま　はじまりの冬"));
        QCOMPARE(later.episode_index(), 2);

        // A volume added before it does not take its place.
        stub.replies["media-deck/7/detail"].replace(
            R"({"deckId":72,)",
            R"({"deckId":73,"originalTitle":"Volume 1.5","coverage":45,"youngCoverage":0,"difficulty":2},
             {"deckId":72,)");
        later.refresh();
        QTRY_COMPARE(later.episodes().size(), 4);
        QCOMPARE(later.episode_index(), 3);

        // Nothing Jiten finds is this book, so nothing is taken for it.
        words.openBook(QStringLiteral("別の本"));
        QTRY_COMPARE(words.state(), QStringLiteral("choosing"));

        // Two works of one name are the user's to tell apart.
        stub.replies[works] = R"({"data":[{"deckId":8,"originalTitle":"くろくま","mediaType":4},
                                          {"deckId":9,"originalTitle":"くろくま","mediaType":4}],
                                  "totalItems":2})";
        words.openBook(QStringLiteral("くろくま 2"));
        QTRY_COMPARE(words.state(), QStringLiteral("choosing"));
        QCOMPARE(words.candidates().size(), 2);
    }

    void an_episode_chosen_during_a_refresh_shows_its_own_words() {
        Fixture fixture(QStringLiteral("ak_valid"));
        JitenStub& stub = fixture.stub;
        JitenWordsViewModel words(nullptr, stub.url());
        words.open(kVideo);
        QTRY_COMPARE(texts(words), QStringList{"笹"});
        stub.held_path = "media-deck/52/vocabulary";
        words.refresh();
        QTRY_COMPARE(stub.count(stub.held_path), 2);
        words.chooseEpisode(1);
        QTRY_VERIFY(!words.updating());
        // The refresh's answer for the other episode comes last.
        stub.release();
        QTest::qWait(100);
        QCOMPARE(words.episode_index(), 1);
        QCOMPARE(texts(words), QStringList{"白"});
    }

    void words_older_than_the_figures_are_asked_for_again() {
        Fixture fixture(QStringLiteral("ak_valid"));
        JitenStub& stub = fixture.stub;
        JitenWordsViewModel words(nullptr, stub.url());
        words.open(kVideo);
        QTRY_COMPARE(texts(words), QStringList{"笹"});
        age_saved_reply("words-2-52", 60);
        stub.replies["media-deck/52/vocabulary"] = R"({"data":{"words":[]}})";
        words.open(kVideo);
        QCOMPARE(texts(words), QStringList{"笹"});
        QTRY_VERIFY(!words.updating());
        QVERIFY(texts(words).isEmpty());
        QCOMPARE(stub.count("media-deck/5/detail"), 1);
    }

    void a_figure_saved_without_the_words_being_learned_is_replaced() {
        Fixture fixture(QStringLiteral("ak_valid"));
        JitenStub& stub = fixture.stub;
        Store store = Store::at_app_roots();
        store.remember_title("Shirokuma & Co+", 5, "しろくま");
        store.save_reply("series-5", QJsonDocument::fromJson(R"({"data":{"mainDeck":{"deckId":5,
            "originalTitle":"しろくま","coverage":70.8,"difficulty":1},"subDecks":[]}})"));
        JitenWordsViewModel words(nullptr, stub.url());
        words.open(kVideo);
        QCOMPARE(words.state(), QStringLiteral("ready"));
        QCOMPARE(words.coverage(), -1);
        QTRY_VERIFY(!words.updating());
        QCOMPARE(words.coverage(), 79);
    }

    void an_episode_on_a_later_page_is_found_and_a_missing_one_reported() {
        Fixture fixture(QStringLiteral("ak_valid"));
        JitenStub& stub = fixture.stub;
        const QString detail = QStringLiteral("media-deck/5/detail");
        stub.replies[detail].replace(R"({"data")", R"({"totalItems":3,"currentOffset":0,"data")");
        stub.replies[detail + QStringLiteral("?offset=2")] =
            R"({"totalItems":3,"currentOffset":2,"data":{"mainDeck":{"deckId":5},"subDecks":[
             {"deckId":52,"originalTitle":"Episode 7","coverage":10,"youngCoverage":1,
              "difficulty":3}]}})";
        JitenWordsViewModel words(nullptr, stub.url());
        words.open(QStringLiteral("/v/[G] Shirokuma & Co+ - 07 [1080p].mkv"));
        QTRY_COMPARE(words.state(), QStringLiteral("ready"));
        QCOMPARE(words.episodes().size(), 4);
        QCOMPARE(words.episode_index(), 3);
        QCOMPARE(words.missing_episode(), -1);
        QCOMPARE(words.coverage(), 11);

        words.open(QStringLiteral("/v/[G] Shirokuma & Co+ - 13 [1080p].mkv"));
        QTRY_COMPARE(words.state(), QStringLiteral("ready"));
        QCOMPARE(words.episode_index(), 0);
        QCOMPARE(words.missing_episode(), 13);
        words.chooseEpisode(1);
        QCOMPARE(words.missing_episode(), -1);
    }

    void a_store_without_roots_touches_no_relative_path() {
        const QTemporaryDir directory;
        const QString before = QDir::currentPath();
        QVERIFY(QDir::setCurrent(directory.path()));
        const auto restore = qScopeGuard([&] { QDir::setCurrent(before); });
        QVERIFY(QDir().mkdir("jiten"));
        QFile key("jiten.json");
        QVERIFY(key.open(QIODevice::WriteOnly));
        key.close();
        Store store({}, {});
        store.clear_api_key();
        QVERIFY(!store.save_api_key("ak"));
        store.save_reply("series-5", QJsonDocument::fromJson("{}"));
        Store without_cache(directory.path().toStdString() + "/data", {});
        QVERIFY(without_cache.save_api_key("ak"));
        QVERIFY(key.exists());
        QVERIFY(QDir("jiten").exists() && QDir("jiten").isEmpty());
    }

    void a_closed_panel_ignores_late_answers() {
        Fixture fixture(QStringLiteral("ak_valid"));
        JitenStub& stub = fixture.stub;
        JitenWordsViewModel words(nullptr, stub.url());
        words.open(kVideo);
        words.close();
        QTRY_COMPARE(stub.count(kAmount), 1);
        QTest::qWait(100);
        QCOMPARE(words.state(), QStringLiteral("idle"));
        QCOMPARE(stub.count(kSearch), 0);
    }
};

QTEST_GUILESS_MAIN(JitenViewModelsTest)
#include "tst_jiten_view_models.moc"
