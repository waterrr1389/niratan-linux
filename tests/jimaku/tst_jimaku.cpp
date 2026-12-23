// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jimaku's client, account and search against a local stand-in.

#include "jimaku_stub.h"
#include "viewmodels/subtitles/jimaku_account_view_model.h"
#include "viewmodels/subtitles/subtitle_search_view_model.h"
#include "../support/file_io.h"
#include "../support/zip_archive.h"
#include "../viewmodels/data_root.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QSignalSpy>
#include <QTest>

#include <vector>

#include "services/jimaku/jimaku_account.h"
#include "services/storage/app_roots.h"

using namespace niratan::jimaku;
using niratan::test::JimakuStub;
using niratan::test::read_file;
using niratan::test::TempDataRoot;
using niratan::viewmodels::JimakuAccountViewModel;
using niratan::viewmodels::SubtitleSearchViewModel;

namespace {

const QByteArray kSrt = "1\n00:00:01,000 --> 00:00:02,000\n星\n";
const auto kSearch = QStringLiteral("/api/entries/search");
const auto kAnimeSearch = kSearch + QStringLiteral("?query=Shirokuma Cafe&anime=true");
const auto kFiles = QStringLiteral("/api/entries/7/files");
const QByteArray kEntry =
    R"({"id":7,"name":"Shirokuma Cafe","japanese_name":"しろくまカフェ","flags":{"anime":true}})";

struct Fixture {
    TempDataRoot data;
    JimakuStub stub;
    // Kept as main keeps it, so every view model asks the stand-in.
    std::shared_ptr<Account> account = Account::shared(stub.url());
    QString folder = data.path() + "/Shirokuma Cafe";
    QString video = folder + "/[Group] Shirokuma Cafe - 05 [1080p].mkv";

    explicit Fixture(const QString& key = QStringLiteral("valid")) {
        QDir().mkpath(folder);
        if (!key.isEmpty()) {
            account->store().key_file().save(key);
        }
        stub.replies.insert(kSearch, {"[]"});
        stub.replies.insert(kAnimeSearch, {"[" + kEntry + "]"});
        stub.replies.insert("/api/entries/7", {kEntry});
        stub.set_files({"Shirokuma Cafe - 05.ja.srt", "Shirokuma Cafe - 04.ja.srt"}, kSrt);
        stub.replies.insert(kFiles + "?episode=5",
                            {"[" + stub.file("Shirokuma Cafe - 05.ja.srt") + "]"});
    }

    void open(SubtitleSearchViewModel& search, double duration = 0) const {
        search.open(QUrl::fromLocalFile(video), duration);
    }

    QStringList saved() const { return QDir(folder).entryList(QDir::Files | QDir::Hidden); }
};

QStringList shown(const SubtitleSearchViewModel& search) {
    QStringList names;
    for (const auto& row : search.files()) {
        names.append(row.toMap().value("name").toString());
    }
    return names;
}

QStringList suggested(const SubtitleSearchViewModel& search) {
    QStringList names;
    for (const auto& row : search.files()) {
        if (row.toMap().value("suggested").toBool()) {
            names.append(row.toMap().value("name").toString());
        }
    }
    return names;
}

QByteArray pack_of(const std::vector<std::pair<const char*, std::string_view>>& entries) {
    const QTemporaryDir dir;
    niratan::test::write_zip(dir.filePath("p.zip").toStdString(), entries);
    return read_file(dir.filePath("p.zip"));
}

}  // namespace

class JimakuTest : public QObject {
    Q_OBJECT

   private slots:
    void searches_go_from_exact_to_loose() {
        QCOMPARE(searches_for("Takagi-san 2"),
                 (QList<Search>{{"Takagi-san 2", true},
                                {"Takagi-san 2", false},
                                {"Takagi-san", true},
                                {"Takagi-san", false}}));
        QCOMPARE(searches_for("劇場版 しろくま").at(2).title, "しろくま");
        QCOMPARE(searches_for("86").size(), 2);
        QVERIFY(searches_for(" ").isEmpty());
    }

    void only_the_season_asked_for_is_taken() {
        const auto entries = parse_entries(R"([{"id":1,"name":"Takagi-san"},
            {"id":2,"name":"Takagi-san 2nd Season","japanese_name":"高木さん 第2期"},
            {"id":3,"name":"Takagi-san Movie"}])");
        QVERIFY(entries);
        QCOMPARE(entry_named(*entries, "Takagi-san"), 0);
        QCOMPARE(entry_named(*entries, "TAKAGI SAN 2"), 1);
        QCOMPARE(entry_named(*entries, "高木さん 2"), 1);
        QCOMPARE(entry_named(*entries, "Takagi-san 3"), std::nullopt);
        QCOMPARE(entry_named(*entries + *entries, "Takagi-san"), std::nullopt);
    }

    void a_year_is_no_part_of_the_name_but_has_to_fit() {
        const auto entries = parse_entries(R"J([{"id":1,"name":"Fruits Basket"},
            {"id":2,"name":"Fruits Basket (2019)"},{"id":3,"name":"Show (2020)"},
            {"id":4,"name":"Air"}])J");
        QVERIFY(entries);
        QCOMPARE(entry_named(*entries, "Fruits Basket"), std::nullopt);
        QCOMPARE(entry_named(*entries, "Fruits Basket", "2019"), 1);
        QCOMPARE(entry_named(*entries, "Fruits Basket", "2001"), std::nullopt);
        QCOMPARE(entry_named(*entries, "Show"), std::nullopt);
        QCOMPARE(entry_named(*entries, "Show", "2020"), 2);
        QCOMPARE(entry_named(*entries, "Air"), 3);
        QCOMPARE(entry_named(*entries, "Air", "2005"), std::nullopt);
    }

    void a_broken_reply_is_not_an_empty_one() {
        QCOMPARE(parse_entries("[]"), QList<Entry>());
        QCOMPARE(parse_files("[]"), QList<RemoteFile>());
        for (const auto* reply : {"", "{}", "<html>", "[1]", R"([{"name":"no id"}])"}) {
            QCOMPARE(parse_entries(reply), std::nullopt);
        }
        QCOMPARE(parse_files(R"([{"name":"a.srt"}])"), std::nullopt);
    }

    void a_key_is_stored_only_once_accepted() {
        const Fixture fixture({});
        const auto file = niratan::storage::data_root() / "jimaku.json";
        JimakuAccountViewModel page;
        page.connectAccount("wrong");
        QTRY_VERIFY(!page.busy());
        QVERIFY(!page.connected());
        QVERIFY(!page.error().isEmpty());
        QVERIFY(!std::filesystem::exists(file));
        page.connectAccount(" valid ");
        QTRY_VERIFY(page.connected());
        QVERIFY(page.error().isEmpty());
        QCOMPARE(QFileInfo(file).permissions() & (QFile::ReadGroup | QFile::ReadOther),
                 QFile::Permissions());
        QVERIFY(fixture.stub.requests.last().raw.toLower().contains("user-agent: niratan"));
        page.disconnectAccount();
        QVERIFY(!page.connected());
        QVERIFY(!std::filesystem::exists(file));
    }

    void failures_are_told_apart_data() {
        QTest::addColumn<int>("status");
        QTest::addColumn<QByteArray>("body");
        QTest::addColumn<int>("failure");
        QTest::newRow("refused key") << 401 << QByteArray("{}") << int(Failure::unauthorized);
        QTest::newRow("gone") << 404 << QByteArray("{}") << int(Failure::not_found);
        QTest::newRow("limit") << 429 << QByteArray("{}") << int(Failure::rate_limited);
        QTest::newRow("broken site") << 502 << QByteArray("x") << int(Failure::unreachable);
        QTest::newRow("no list") << 200 << QByteArray("<html>") << int(Failure::unexpected);
        QTest::newRow("empty") << 200 << QByteArray("[]") << int(Failure::none);
    }

    void failures_are_told_apart() {
        QFETCH(int, status);
        QFETCH(QByteArray, body);
        QFETCH(int, failure);
        Fixture fixture;
        fixture.stub.replies.insert(kFiles, {body, status, "x-ratelimit-reset-after: 60\r\n"});
        std::optional<Answer<QList<RemoteFile>>> answer;
        fixture.account->client().files(7, {}, this, [&answer](auto reply) { answer = reply; });
        QTRY_VERIFY(answer);
        QCOMPARE(int(answer->failure), failure);
        QCOMPARE(answer->value.has_value(), failure == int(Failure::none));
    }

    void requests_keep_to_the_sites_limit() {
        Fixture fixture;
        const QByteArray none_left = "x-ratelimit-remaining: 0\r\nx-ratelimit-reset-after: 0.3\r\n";
        fixture.stub.next = {{"[]", 200, none_left}, {"{}", 429, none_left}};
        QElapsedTimer clock;
        clock.start();
        QList<qint64> answered;
        for (int request = 0; request < 2; ++request) {
            fixture.account->client().files(7, {}, this, [&](const auto& answer) {
                QVERIFY(answer.value);
                answered.append(clock.elapsed());
            });
        }
        QTRY_COMPARE(answered.size(), 2);
        // The second waits for its turn, is refused and goes out once more.
        QCOMPARE(fixture.stub.count(kFiles), 3);
        QVERIFY2(answered.at(1) >= 600, qPrintable(QString::number(answered.at(1))));
    }

    void a_long_wait_ends_in_an_error_only_for_who_looks_on() {
        Fixture fixture;
        auto& client = fixture.account->client();
        fixture.stub.next = {
            {"[]", 200, "x-ratelimit-remaining: 0\r\nx-ratelimit-reset-after: 60\r\n"}};
        QList<Failure> failures;
        const auto note = [&failures](const auto& answer) { failures.append(answer.failure); };
        client.files(7, {}, this, note);
        QTRY_COMPARE(failures, QList{Failure::none});
        client.files(7, {}, this, note);
        QTRY_COMPARE(failures, (QList{Failure::none, Failure::rate_limited}));
        QCOMPARE(fixture.stub.count(kFiles), 1);
        QVERIFY(!client.waiting());

        auto run = std::make_unique<QObject>();
        client.files(7, {}, run.get(), note, Patience::long_run);
        QVERIFY(client.waiting());
        QTest::qWait(30);
        QCOMPARE(failures.size(), 2);
        run.reset();
        // Someone who looks on is not kept behind it.
        client.files(7, {}, this, note);
        QTRY_COMPARE(failures.size(), 3);
        QVERIFY(!client.waiting());
    }

    void a_refused_download_goes_out_again() {
        Fixture fixture;
        const auto path = QStringLiteral("/entry/7/download/Shirokuma Cafe - 05.ja.srt");
        const auto good = fixture.stub.replies.value(path);
        fixture.stub.replies.insert(path, {"{}", 429, "retry-after: 0.2\r\n"});
        std::optional<Answer<QByteArray>> answer;
        fixture.account->client().download(
            {"a.srt", path, 1}, this, [&answer](auto reply) { answer = reply; },
            Patience::long_run);
        QTRY_VERIFY(fixture.account->client().waiting());
        fixture.stub.replies.insert(path, good);
        QTRY_VERIFY(answer);
        QCOMPARE(answer->value, kSrt);
        QTRY_VERIFY(!fixture.account->client().waiting());
    }

    void a_drama_beside_its_anime_is_listed() {
        Fixture fixture;
        fixture.stub.replies.insert(kSearch + "?query=Shirokuma Cafe&anime=false",
                                    {R"([{"id":8,"name":"Shirokuma Cafe","flags":{}}])"});
        SubtitleSearchViewModel search;
        fixture.open(search);
        QTRY_COMPARE(search.state(), "choosing");
        QCOMPARE(search.candidates().size(), 2);
        QCOMPARE(fixture.stub.count(kSearch), 2);
    }

    void the_key_stays_with_the_site() {
        Fixture fixture;
        auto& client = fixture.account->client();
        std::optional<Answer<QByteArray>> answer;
        const auto got = [&answer](auto reply) { answer = reply; };
        const auto path = QStringLiteral("/entry/7/download/Shirokuma Cafe - 05.ja.srt");
        const RemoteFile file{"a.srt", fixture.stub.url() + path, 1};

        client.download(file, this, got);
        QTRY_VERIFY(answer);
        QCOMPARE(answer->value, kSrt);
        QCOMPARE(fixture.stub.requests.last().key, "");

        answer.reset();
        fixture.stub.files_need_key = true;
        client.download(file, this, got);
        QTRY_VERIFY(answer);
        QCOMPARE(answer->value, kSrt);
        QCOMPARE(fixture.stub.count(path), 3);
        QCOMPARE(fixture.stub.requests.last().key, "valid");

        // Another host is never asked, by address or by redirect.
        const JimakuStub other;
        answer.reset();
        client.download({"a.srt", "http://localhost:1/a.srt", 1}, this, got);
        QTRY_VERIFY(answer);
        QCOMPARE(answer->failure, Failure::unexpected);
        answer.reset();
        fixture.stub.replies.insert(path,
                                    {{}, 302, "Location: " + other.url().toUtf8() + "/a.srt\r\n"});
        client.download(file, this, got);
        QTRY_VERIFY(answer);
        QVERIFY(!answer->value);
        QVERIFY(other.requests.isEmpty());
    }

    void a_download_stops_at_its_limit() {
        Fixture fixture;
        fixture.stub.replies.insert("/big.srt", {QByteArray(16 * 1024 * 1024 + 1, 'a')});
        std::optional<Answer<QByteArray>> answer;
        fixture.account->client().download({"big.srt", "/big.srt", 5}, this,
                                           [&answer](auto reply) { answer = reply; });
        QTRY_VERIFY_WITH_TIMEOUT(answer, 20000);
        QCOMPARE(answer->failure, Failure::too_large);
    }

    void a_request_ends_with_what_asked_for_it() {
        Fixture fixture;
        fixture.stub.held = kFiles;
        auto context = std::make_unique<QObject>();
        bool answered = false;
        fixture.account->client().files(7, {}, context.get(),
                                        [&](const auto&) { answered = true; });
        QTRY_COMPARE(fixture.stub.count(kFiles), 1);
        context.reset();
        // The next one does not wait for it.
        fixture.stub.held.clear();
        bool next = false;
        fixture.account->client().files(7, {}, this, [&](const auto&) { next = true; });
        QTRY_VERIFY(next);
        QVERIFY(!answered);
    }

    void the_episode_is_found_and_saved_beside_the_video() {
        Fixture fixture;
        SubtitleSearchViewModel search;
        QSignalSpy installed(&search, &SubtitleSearchViewModel::installed);
        fixture.open(search, 2);
        QTRY_COMPARE(search.state(), "files");
        QCOMPARE(search.title(), "Shirokuma Cafe");
        QCOMPARE(search.episode(), 5);
        QCOMPARE(shown(search), QStringList{"Shirokuma Cafe - 05.ja.srt"});
        QCOMPARE(suggested(search), shown(search));
        search.setShowAll(true);
        QCOMPARE(search.files().size(), 2);
        search.setShowAll(false);
        search.download(0);
        QTRY_COMPARE(installed.size(), 1);
        const QString path = fixture.folder + "/[Group] Shirokuma Cafe - 05 [1080p].ja.srt";
        QCOMPARE(installed.first().at(0).toUrl().toLocalFile(), path);
        QCOMPARE(read_file(path), kSrt);
        QCOMPARE(search.state(), "files");
        QVERIFY(search.download_error().isEmpty());

        // The title is not searched for again.
        const int searches = fixture.stub.count(kSearch);
        fixture.open(search);
        QTRY_COMPARE(search.state(), "files");
        QCOMPARE(fixture.stub.count(kSearch), searches);
    }

    void a_title_that_is_not_certain_is_left_to_the_user() {
        Fixture fixture;
        fixture.stub.replies.insert(
            kAnimeSearch,
            {R"([{"id":7,"name":"Shirokuma Cafe 2nd Season","flags":{"anime":true}}])"});
        SubtitleSearchViewModel search;
        fixture.open(search);
        QTRY_COMPARE(search.state(), "choosing");
        QCOMPARE(search.candidates().size(), 1);
        QCOMPARE(fixture.stub.count(kFiles), 0);
        search.chooseEntry(0);
        QTRY_COMPARE(search.state(), "files");
        search.search("Other");
        QVERIFY(search.can_cancel());
        search.cancelSearch();
        QTRY_COMPARE(search.state(), "files");
    }

    void another_episode_is_shown_only_on_request() {
        Fixture fixture;
        fixture.stub.set_files({"Shirokuma Cafe - 17.ja.srt", "Shirokuma Cafe - 18.ja.srt"}, kSrt);
        // Jimaku knows that 17 is this season's fifth.
        fixture.stub.replies.insert(kFiles + "?episode=5",
                                    {"[" + fixture.stub.file("Shirokuma Cafe - 17.ja.srt") + "]"});
        fixture.stub.replies.insert(kFiles + "?episode=9", {"[]"});
        SubtitleSearchViewModel search;
        fixture.open(search);
        QTRY_COMPARE(shown(search), QStringList{"Shirokuma Cafe - 17.ja.srt"});
        QVERIFY(suggested(search).isEmpty());
        QVERIFY(!search.notice().isEmpty());
        search.setEpisode(9);
        QTRY_COMPARE(fixture.stub.count(kFiles), 3);
        QCOMPARE(shown(search), QStringList());
        QVERIFY(!search.notice().isEmpty());
        search.setShowAll(true);
        QCOMPARE(search.files().size(), 2);
    }

    void a_pack_gives_the_episode_or_shows_its_files() {
        Fixture fixture;
        fixture.stub.set_files({"Shirokuma Cafe (01-12).zip", "Shirokuma Cafe.7z"}, {});
        const auto pack = QStringLiteral("/entry/7/download/Shirokuma Cafe (01-12).zip");
        fixture.stub.replies.insert(
            pack,
            {pack_of({{"Shirokuma Cafe/04.ja.srt", "x"},
                      {"Shirokuma Cafe/05.ja.srt", std::string_view(kSrt)}})});
        SubtitleSearchViewModel search;
        QSignalSpy installed(&search, &SubtitleSearchViewModel::installed);
        fixture.open(search);
        QTRY_COMPARE(search.files().size(), 2);
        search.download(1);
        QCOMPARE(search.downloading_row(), -1);
        search.download(0);
        QTRY_COMPARE(installed.size(), 1);

        fixture.stub.replies.insert(
            pack, {pack_of({{"04.ja.srt", std::string_view(kSrt)}, {"06.ja.srt", "x"}})});
        fixture.open(search);
        QTRY_COMPARE(search.files().size(), 2);
        search.download(0);
        QTRY_VERIFY(!search.pack().isEmpty());
        QVERIFY(search.files().isEmpty());
        QVERIFY(!search.notice().isEmpty());
        QCOMPARE(installed.size(), 1);
        search.leavePack();
        QCOMPARE(search.files().size(), 2);

        fixture.stub.replies.insert(pack, {"not a pack"});
        search.download(0);
        QTRY_VERIFY(!search.download_error().isEmpty());
        QCOMPARE(installed.size(), 1);
    }

    // What a pack calls itself is no guess to save by.
    void a_doubtful_pack_is_shown_and_never_saved_by_itself() {
        for (const auto* name :
             {"Shirokuma Cafe S2.zip", "Shirokuma Cafe OVA.zip", "Other Show.zip"}) {
            Fixture fixture;
            fixture.stub.set_files({name}, {});
            fixture.stub.replies.insert("/entry/7/download/" + QString::fromLatin1(name),
                                        {pack_of({{"05.ja.srt", std::string_view(kSrt)}})});
            SubtitleSearchViewModel search;
            QSignalSpy installed(&search, &SubtitleSearchViewModel::installed);
            fixture.open(search);
            QTRY_COMPARE(search.files().size(), 1);
            search.download(0);
            QTRY_VERIFY(!search.pack().isEmpty());
            QCOMPARE(shown(search), QStringList{"05.ja.srt"});
            QVERIFY(suggested(search).isEmpty());
            QVERIFY(installed.isEmpty());
            QVERIFY(fixture.saved().isEmpty());
            // The user may still take it.
            search.download(0);
            QCOMPARE(installed.size(), 1);
        }
    }

    void a_wrong_file_is_refused_and_leaves_nothing() {
        Fixture fixture;
        fixture.stub.set_files({"Shirokuma Cafe - 05.ja.srt"}, "<html>Please log in</html>");
        SubtitleSearchViewModel search;
        QSignalSpy installed(&search, &SubtitleSearchViewModel::installed);
        fixture.open(search);
        QTRY_COMPARE(search.files().size(), 1);
        search.download(0);
        QTRY_VERIFY(!search.download_error().isEmpty());
        QVERIFY(installed.isEmpty());
        QVERIFY(fixture.saved().isEmpty());
    }

    void a_late_answer_never_reaches_another_video() {
        Fixture fixture;
        fixture.stub.held = QStringLiteral("/entry/7/download/Shirokuma Cafe - 05.ja.srt");
        SubtitleSearchViewModel search;
        QSignalSpy installed(&search, &SubtitleSearchViewModel::installed);
        fixture.open(search);
        QTRY_COMPARE(search.state(), "files");
        search.download(0);
        QTRY_COMPARE(fixture.stub.count(fixture.stub.held), 1);
        search.close();
        QCOMPARE(search.state(), "idle");
        QCOMPARE(search.downloading_row(), -1);
        QTest::qWait(50);
        QVERIFY(installed.isEmpty());
        QVERIFY(fixture.saved().isEmpty());
    }

    void a_missing_or_refused_key_leads_to_settings() {
        Fixture fixture({});
        SubtitleSearchViewModel search;
        fixture.open(search);
        QCOMPARE(search.state(), "needsKey");
        QVERIFY(fixture.stub.requests.isEmpty());
        fixture.account->store().key_file().save("replaced");
        search.retry();
        QTRY_COMPARE(search.state(), "needsKey");
        QVERIFY(!search.message().isEmpty());
    }
};

QTEST_GUILESS_MAIN(JimakuTest)
#include "tst_jimaku.moc"
