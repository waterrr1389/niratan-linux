// SPDX-License-Identifier: GPL-3.0-or-later
//
// SubDL's client, account, search and season against a local stand-in.

#include "subdl_stub.h"
#include "viewmodels/subtitles/subdl_account_view_model.h"
#include "viewmodels/subtitles/subtitle_search_view_model.h"
#include "viewmodels/subtitles/subtitle_season_view_model.h"
#include "../viewmodels/data_root.h"

#include <QDir>
#include <QFileInfo>
#include <QSignalSpy>
#include <QTest>

#include "services/jimaku/jimaku_account.h"
#include "services/storage/app_roots.h"
#include "services/subdl/subdl_account.h"

using namespace niratan::subdl;
using niratan::profiles::ContentLanguage;
using niratan::test::read_file;
using niratan::test::SubdlStub;
using niratan::test::TempDataRoot;
using niratan::test::write_file;
using niratan::viewmodels::SubdlAccountViewModel;
using niratan::viewmodels::SubtitleSearchViewModel;
using niratan::viewmodels::SubtitleSeasonViewModel;

namespace {

const QByteArray kTime = "1\n00:00:01,000 --> 00:00:02,000\n";
const QByteArray kSrt = kTime + "It's over there.\n";
const auto kFileSearch = QStringLiteral("/api/v2/files/search");
const auto kTitleSearch = QStringLiteral("/api/v2/movies/search");
const auto kSubtitles = QStringLiteral("/api/v2/subtitles/search");
const QByteArray kQuota =
    R"({"error":{"code":"quota_exceeded","message":"Daily request quota exceeded."}})";

QJsonObject breaking_bad(int season = 0, int episode = 0) {
    auto work = SubdlStub::work(1234, "Breaking Bad", 2008);
    if (season > 0) {
        work.insert("season", season);
        work.insert("episode", episode);
    }
    return work;
}

QString numbered(const QString& pattern, int episode) {
    return pattern.arg(episode, 2, 10, QChar(u'0'));
}

struct Fixture {
    TempDataRoot data;
    SubdlStub stub;
    std::shared_ptr<Account> account = Account::shared(stub.url());
    // So that nothing here ever asks the real Jimaku.
    SubdlStub jimaku_stub;
    std::shared_ptr<niratan::jimaku::Account> jimaku =
        niratan::jimaku::Account::shared(jimaku_stub.url());
    QString folder = data.path() + "/Private Folder";
    QString video = folder + "/Breaking.Bad.S05E14.1080p.BluRay.x264-DEMAND.mkv";

    explicit Fixture(const QString& key = QStringLiteral("valid")) {
        QDir().mkpath(folder);
        niratan::test::use_profile(ContentLanguage::english);
        if (!key.isEmpty()) {
            account->store().key_file().save(key);
        }
        stub.set_works(breaking_bad(5, 14), {breaking_bad()});
        add_single("a1", "Breaking.Bad.S05E14.1080p.BluRay.x264-DEMAND");
        stub.set_subtitles({subtitles});
    }

    QJsonArray subtitles;

    void add_single(const QString& id, const QString& release, const QByteArray& text = kSrt) {
        subtitles.append(SubdlStub::subtitle(id, release));
        stub.replies.insert(SubdlStub::download_path(id),
                            {SubdlStub::zip({{(release + ".srt").toUtf8(), text}})});
        stub.set_subtitles(subtitles);
    }

    // Episodes 1 to `count` of the fifth season.
    QStringList season(int count) const {
        QStringList videos;
        for (int episode = 1; episode <= count; ++episode) {
            videos.append(folder + u'/' + numbered("Breaking.Bad.S05E%1.WEB.mkv", episode));
            write_file(videos.last(), "video");
        }
        return videos;
    }

    void open(SubtitleSearchViewModel& search) const { search.open(QUrl::fromLocalFile(video), 0); }

    int downloads() const {
        return int(std::ranges::count_if(
            stub.requests, [](const auto& request) { return request.path.endsWith("/download"); }));
    }
    QStringList saved() const {
        return QDir(folder).entryList({"*.srt", "*.ass", "*.tmp"}, QDir::Files | QDir::Hidden);
    }
};

QStringList column(const SubtitleSearchViewModel& search, const char* name) {
    QStringList values;
    for (const auto& row : search.files()) {
        values.append(row.toMap().value(QString::fromLatin1(name)).toString());
    }
    return values;
}

void open_season(SubtitleSeasonViewModel& season, const QStringList& videos) {
    season.open(videos);
    QTRY_COMPARE(season.state(), "files");
    QTRY_VERIFY(season.activity().isEmpty());
}

}  // namespace

class SubdlTest : public QObject {
    Q_OBJECT

   private slots:
    void a_key_is_stored_only_once_accepted() {
        Fixture fixture({});
        const auto file = niratan::storage::data_root() / "subdl.json";
        fixture.stub.replies.insert(
            "/api/v2/me", {R"({"plan":{"name":"Free"},"usage":{"downloads":{"remaining":47}}})"});
        SubdlAccountViewModel page;
        page.connectAccount("wrong");
        QTRY_VERIFY(!page.busy());
        QVERIFY(!page.connected());
        QVERIFY(page.error().contains("SubDL"));
        QVERIFY(!std::filesystem::exists(file));
        page.connectAccount(" valid ");
        QTRY_VERIFY(page.connected());
        QCOMPARE(page.downloads_left(), 47);
        QCOMPARE(QFileInfo(file).permissions() &
                     (QFile::ReadGroup | QFile::ReadOther | QFile::WriteGroup | QFile::WriteOther),
                 QFile::Permissions());

        // A gate in front of the site says nothing about the key.
        fixture.stub.replies.insert("/api/v2/me", {"<html>Just a moment</html>", 403});
        page.refresh();
        QTRY_VERIFY(!page.error().isEmpty());
        QVERIFY(page.connected());
        QCOMPARE(fixture.account->store().key_file().key(), "valid");

        page.disconnectAccount();
        QVERIFY(!page.connected());
        QVERIFY(!std::filesystem::exists(file));
        // No address ever holds the key.
        for (const auto& request : std::as_const(fixture.stub.requests)) {
            QVERIFY(!request.raw.left(request.raw.indexOf('\n')).contains("valid"));
        }
    }

    void failures_are_told_apart_data() {
        QTest::addColumn<int>("status");
        QTest::addColumn<QByteArray>("body");
        QTest::addColumn<int>("failure");
        QTest::addColumn<int>("requests");
        // What may be due to the form of the id is asked for in the other one.
        const auto row = [](const char* tag, int status, const QByteArray& body, Failure failure,
                            int requests = 1) {
            QTest::newRow(tag) << status << body << int(failure) << requests;
        };
        row("refused key", 401, R"({"error":{"code":"unauthorized"}})", Failure::unauthorized);
        row("refused key, older form", 403, R"({"status":false,"error":"not_authorized"})",
            Failure::unauthorized);
        row("gate", 403, "<html>", Failure::unreachable);
        row("paid", 402, R"({"error":{"code":"pro_required"}})", Failure::needs_payment);
        row("day's share", 429, kQuota, Failure::quota_used_up);
        row("day's share, older form", 429, R"({"error":"api_download_limit_exceeded"})",
            Failure::quota_used_up);
        row("too fast", 429, R"({"error":"rate_limit"})", Failure::rate_limited);
        row("no word on why", 429, "", Failure::rate_limited);
        row("broken site", 502, "x", Failure::unreachable);
        row("no list", 200, "<html>", Failure::unexpected, 2);
        row("error with a good status", 200, R"({"status":false,"error":"x"})", Failure::unexpected,
            2);
        row("nothing readable", 200, R"({"subtitles":[{"foo":1}]})", Failure::unexpected, 2);
        row("nothing there", 404, R"({"error":"not_found"})", Failure::not_found, 2);
        row("not understood", 400, R"({"error":"invalid sd_id"})", Failure::not_found, 2);
        row("empty", 200, R"({"subtitles":[]})", Failure::none, 2);
    }

    void failures_are_told_apart() {
        QFETCH(int, status);
        QFETCH(QByteArray, body);
        QFETCH(int, failure);
        QFETCH(int, requests);
        Fixture fixture;
        fixture.stub.replies.insert(kSubtitles, {body, status, "retry-after: 60\r\n"});
        std::optional<Answer<QList<niratan::subtitles::SiteFile>>> answer;
        fixture.account->client().files({.entry = "1"}, this,
                                        [&answer](auto reply) { answer = std::move(reply); });
        QTRY_VERIFY(answer);
        QCOMPARE(int(answer->failure), failure);
        QCOMPARE(answer->value.has_value(), failure == int(Failure::none));
        QCOMPARE(fixture.stub.count(kSubtitles), requests);
    }

    // SubDL writes a work's id as "sd12" and as 12; which one the list of files
    // takes is not known.
    void a_refused_form_of_the_id_is_no_missing_file_data() {
        QTest::addColumn<QJsonValue>("given");
        QTest::addColumn<QString>("taken");
        QTest::addColumn<int>("status");
        QTest::addColumn<QByteArray>("refusal");
        const QByteArray empty = R"({"subtitles":[]})";
        QTest::newRow("plain, nothing") << QJsonValue(1234) << "sd1234" << 200 << empty;
        QTest::newRow("plain, error") << QJsonValue(1234) << "sd1234" << 400 << QByteArray("{}");
        QTest::newRow("prefixed, nothing") << QJsonValue("sd1234") << "1234" << 200 << empty;
        QTest::newRow("prefixed, unreadable")
            << QJsonValue("sd1234") << "1234" << 200 << QByteArray(R"({"status":false})");
    }

    void a_refused_form_of_the_id_is_no_missing_file() {
        QFETCH(QJsonValue, given);
        QFETCH(QString, taken);
        QFETCH(int, status);
        QFETCH(QByteArray, refusal);
        Fixture fixture;
        auto work = breaking_bad(5, 14);
        work.insert("sd_id", given);
        fixture.stub.set_works(work, {work});
        const auto good = fixture.stub.replies.value(kSubtitles);
        fixture.stub.replies.insert(kSubtitles, {refusal, status});
        const QString common = "&type=tv&languages=en&unpack=1&subs_per_page=30&season=5";
        for (const auto* more : {"&episode=14", "&full_season=1"}) {
            fixture.stub.replies.insert(kSubtitles + "?sd_id=" + taken + common + more, good);
        }
        SubtitleSearchViewModel search;
        fixture.open(search);
        QTRY_COMPARE(search.state(), "files");
        QCOMPARE(column(search, "suggested"), QStringList{"true"});
        QCOMPARE(fixture.stub.count(kSubtitles), 3);
        // Known by now, the form costs nothing any more.
        fixture.open(search);
        QTRY_COMPARE(search.state(), "files");
        QCOMPARE(fixture.stub.count(kSubtitles), 5);
    }

    void a_work_no_form_finds_is_said_to_be_gone() {
        Fixture fixture;
        fixture.stub.replies.insert(kSubtitles, {R"({"error":"bad_request"})", 400});
        SubtitleSearchViewModel search;
        fixture.open(search);
        QTRY_COMPARE(search.state(), "failed");
        QVERIFY(!search.message().isEmpty());
    }

    void missing_fields_leave_a_file_uncertain() {
        const auto page = parse_files(R"({"subtitles":[
            {"n_id":"a","release_name":"Show.S01E05.WEB"},
            {"n_id":"b","release_name":"Show.S01E05.WEB","lang":"english"},
            {"url":"/subtitle/1-2.zip","release_name":"Show.S01E05.WEB","lang":"english"},
            {"n_id":"c","release_name":"Show.S01E05.WEB","lang":"french"},
            {"n_id":"d","release_name":"Show.S01E05.WEB","lang":"english","ai_translated":true},
            {"n_id":"e","release_name":"Show.S01E05.WEB","lang":"english",
             "comment":"Machine translated"},
            {"n_id":"i","release_name":"Show.S01E05.WEB","lang":"english","author":"SUBDL AI"},
            {"n_id":"j","release_name":"Show.S01E05.WEB","lang":"english",
             "comment":"ترجمه ماشینی"},
            {"n_id":"f","release_name":"Show.S01.WEB","lang":"english","full_season":true},
            {"n_id":"../x","release_name":"Show.S01E05.WEB","lang":"english"},
            {"n_id":"g","release_name":"Show.S01E05.WEB","language":"EN","hi":1,
             "unpack_files":[{"name":"Show.S01E05.ass"},{"name":"readme.txt"}]},
            {"n_id":"h","release_name":"Show.S01E05.WEB","language":"EN",
             "unpack_files":[{"name":"Show.idx"},{"name":"Show.sub"}]}]})");
        QVERIFY(page);
        QStringList ids;
        for (const auto& file : page->files) {
            ids.append(file.address);
        }
        QCOMPARE(ids, (QStringList{"a", "b", "f", "g", "h"}));
        using niratan::subtitles::FileKind;
        // What is in it is not known, so it may be shown but not trusted.
        QVERIFY(page->files.at(0).contents.first().facts.unclear);
        QVERIFY(page->files.at(1).contents.first().facts.unclear);
        QCOMPARE(page->files.at(2).kind, FileKind::pack);
        QVERIFY(page->files.at(2).contents.isEmpty());
        QCOMPARE(page->files.at(3).name, "Show.S01E05.WEB.ass");
        QVERIFY(!page->files.at(3).contents.first().facts.unclear);
        QCOMPARE(page->files.at(3).contents.first().facts.lesser, 1);
        QCOMPARE(page->files.at(4).kind, FileKind::closed_pack);
    }

    void the_key_never_follows_to_another_host() {
        Fixture fixture;
        SubdlStub other;
        other.replies.insert("/file.zip", {"zip"});
        const auto fetch = [&] {
            std::optional<Answer<QByteArray>> answer;
            fixture.account->client().download("a1", this,
                                               [&answer](auto reply) { answer = reply; });
            return QTest::qWaitFor([&answer] { return answer.has_value(); }) ? *answer
                                                                             : Answer<QByteArray>();
        };
        const auto path = SubdlStub::download_path("a1");
        fixture.stub.replies.insert(
            path, {{}, 302, "Location: " + other.url().toUtf8() + "/file.zip\r\n"});
        QCOMPARE(fetch().value, "zip");
        QCOMPARE(other.requests.size(), 1);
        QVERIFY(!other.requests.first().raw.contains("valid"));

        fixture.stub.replies.insert(path, {{}, 302, "Location: /api/moved\r\n"});
        fixture.stub.replies.insert("/api/moved", {"moved"});
        QCOMPARE(fetch().value, "moved");
        QCOMPARE(fixture.stub.requests.last().key, "Bearer valid");

        // In a circle, and to something that is no web address.
        fixture.stub.replies.insert(path, {{}, 302, "Location: " + path.toUtf8() + "\r\n"});
        QVERIFY(!fetch().value);
        fixture.stub.replies.insert(path, {{}, 302, "Location: file:///etc/passwd\r\n"});
        QVERIFY(!fetch().value);
    }

    void a_search_reads_further_pages_within_its_limit() {
        Fixture fixture;
        QJsonArray page;
        for (int file = 0; file < 30; ++file) {
            page.append(SubdlStub::subtitle(QStringLiteral("p%1").arg(file), "Show.S01E05.WEB"));
        }
        fixture.stub.set_subtitles(page);
        const auto ask = [&] {
            qsizetype found = -1;
            fixture.account->client().files(
                {.entry = "1", .most_pages = 3}, this,
                [&found](const auto& reply) { found = reply.value->size(); });
            return QTest::qWaitFor([&found] { return found >= 0; }) ? found : -1;
        };
        // The same page again ends it.
        QCOMPARE(ask(), 30);
        QCOMPARE(fixture.stub.count(kSubtitles), 2);
        for (const int number : {2, 3, 4}) {
            fixture.stub.replies.insert(
                kSubtitles + "?sd_id=1&type=tv&languages=en&unpack=1&subs_per_page=30&page=" +
                    QString::number(number),
                {[&] {
                    QJsonArray more;
                    for (int file = 0; file < 30; ++file) {
                        more.append(SubdlStub::subtitle(
                            QStringLiteral("q%1-%2").arg(number).arg(file), "Show.S01E05.WEB"));
                    }
                    return SubdlStub::json({{"subtitles", more}});
                }()});
        }
        QCOMPARE(ask(), 90);
        QCOMPARE(fixture.stub.count(kSubtitles), 5);
    }

    void the_episode_is_found_and_saved_beside_the_video() {
        Fixture fixture;
        // Curly quotes and a dash in Windows-1252.
        fixture.subtitles = {};
        fixture.add_single("hi", "Breaking.Bad.S05E14.BluRay.SDH.x264-DEMAND");
        fixture.add_single("a1", "Breaking.Bad.S05E14.1080p.BluRay.x264-DEMAND",
                           kTime + "\x93It\x92s over \x97 caf\xe9\x94\n");
        fixture.add_single("other", "Breaking.Bad.S05E13.1080p.BluRay.x264-DEMAND");
        SubtitleSearchViewModel search;
        QSignalSpy installed(&search, &SubtitleSearchViewModel::installed);
        fixture.open(search);
        QCOMPARE(search.site_name(), "SubDL");
        QTRY_COMPARE(search.state(), "files");
        QCOMPARE(search.title(), "Breaking Bad (2008)");
        QCOMPARE(search.season(), 5);
        QCOMPARE(search.episode(), 14);
        QCOMPARE(column(search, "name"),
                 (QStringList{"Breaking.Bad.S05E14.1080p.BluRay.x264-DEMAND.srt",
                              "Breaking.Bad.S05E14.BluRay.SDH.x264-DEMAND.srt"}));
        QCOMPARE(column(search, "suggested"), (QStringList{"true", "false"}));
        QVERIFY(column(search, "detail").at(1).contains("hard of hearing"));
        QCOMPARE(fixture.downloads(), 0);
        for (const auto& request : std::as_const(fixture.stub.requests)) {
            QVERIFY(!request.raw.contains("Private"));
        }

        search.download(0);
        QTRY_COMPARE(installed.size(), 1);
        const QString path =
            fixture.folder + "/Breaking.Bad.S05E14.1080p.BluRay.x264-DEMAND.en.srt";
        QCOMPARE(installed.first().at(0).toUrl().toLocalFile(), path);
        QCOMPARE(read_file(path), kTime + "“It’s over — café”\n");

        // The title is not searched for again.
        fixture.open(search);
        QTRY_COMPARE(search.state(), "files");
        QCOMPARE(search.title(), "Breaking Bad (2008)");
        QCOMPARE(fixture.stub.count(kFileSearch), 1);
        QCOMPARE(fixture.stub.count(kTitleSearch), 1);
    }

    void a_work_that_is_not_certain_is_left_to_the_user_data() {
        QTest::addColumn<QJsonObject>("match");
        QTest::addColumn<QJsonArray>("by_title");
        QTest::newRow("another work")
            << SubdlStub::work(1, "Bad Boys", 1995, "movie") << QJsonArray{breaking_bad()};
        QTest::newRow("another episode") << breaking_bad(4, 14) << QJsonArray{breaking_bad()};
        QTest::newRow("two of one name")
            << breaking_bad(5, 14)
            << QJsonArray{breaking_bad(), SubdlStub::work(9, "Breaking Bad", 2030)};
        QTest::newRow("nothing") << QJsonObject() << QJsonArray();
    }

    void a_work_that_is_not_certain_is_left_to_the_user() {
        QFETCH(QJsonObject, match);
        QFETCH(QJsonArray, by_title);
        Fixture fixture;
        fixture.stub.set_works(match, by_title);
        SubtitleSearchViewModel search;
        fixture.open(search);
        QTRY_COMPARE(search.state(), "choosing");
        QCOMPARE(fixture.stub.count(kSubtitles), 0);
        QVERIFY(!search.chooser_hint().isEmpty());
        if (!by_title.isEmpty()) {
            search.chooseEntry(0);
            QTRY_COMPARE(search.state(), "files");
        }
    }

    void a_failed_search_says_why() {
        Fixture fixture;
        SubtitleSearchViewModel search;
        // The file name cannot be read, so the title alone decides.
        for (const auto& reply : {SubdlStub::Reply{R"({"error":{"code":"bad_request"}})", 400},
                                  SubdlStub::Reply{"<html>"}}) {
            fixture.stub.replies.insert(kFileSearch, reply);
            fixture.open(search);
            QTRY_COMPARE(search.state(), "files");
        }
        for (const auto& path : {kFileSearch, kTitleSearch, kSubtitles}) {
            const auto good = fixture.stub.replies.value(path);
            fixture.stub.replies.insert(path, {kQuota, 429});
            fixture.open(search);
            QTRY_COMPARE(search.state(), "failed");
            QVERIFY(search.message().contains("limit is used up"));
            fixture.stub.replies.insert(path, good);
        }
        fixture.account->store().key_file().save("replaced");
        fixture.open(search);
        QTRY_COMPARE(search.state(), "needsKey");
        QVERIFY(search.message().contains("did not accept"));
    }

    // Files that do not say which of two remakes they are for are shown only.
    void a_shared_name_stays_uncertain_after_the_choice() {
        Fixture fixture;
        fixture.stub.set_works(breaking_bad(5, 14),
                               {breaking_bad(), SubdlStub::work(9, "Breaking Bad", 2030)});
        SubtitleSearchViewModel search;
        fixture.open(search);
        QTRY_COMPARE(search.state(), "choosing");
        search.chooseEntry(0);
        QTRY_COMPARE(search.state(), "files");
        QCOMPARE(column(search, "suggested"), QStringList{"false"});
        // Also when the choice is remembered.
        fixture.open(search);
        QTRY_COMPARE(search.state(), "files");
        QCOMPARE(column(search, "suggested"), QStringList{"false"});
    }

    void a_folders_name_is_not_sent_unseen() {
        Fixture fixture;
        fixture.video = fixture.folder + "/S05E14.mkv";
        SubtitleSearchViewModel search;
        fixture.open(search);
        QCOMPARE(search.state(), "choosing");
        QCOMPARE(search.query(), "Private Folder");
        QVERIFY(search.chooser_hint().contains("does not say"));
        QVERIFY(fixture.stub.requests.isEmpty());
        search.search("Breaking Bad");
        QTRY_COMPARE(search.candidates().size(), 1);
        QCOMPARE(fixture.stub.count(kFileSearch), 0);
    }

    void the_season_and_episode_can_be_corrected() {
        Fixture fixture;
        SubtitleSearchViewModel search;
        fixture.open(search);
        QTRY_COMPARE(search.state(), "files");
        fixture.subtitles = {};
        fixture.add_single("b1", "Breaking.Bad.S04E02.BluRay");
        search.setSeason(4);
        search.setEpisode(2);
        QTRY_COMPARE(column(search, "name"), QStringList{"Breaking.Bad.S04E02.BluRay.srt"});
        QVERIFY(std::ranges::any_of(fixture.stub.requests, [](const auto& request) {
            return request.raw.contains("season=4&episode=2");
        }));
        QCOMPARE(column(search, "suggested"), QStringList{"true"});
    }

    void a_pack_is_downloaded_once_for_its_files() {
        Fixture fixture;
        const QStringList names{"Breaking.Bad.S05E13.srt", "Breaking.Bad.S05E14.srt"};
        fixture.stub.set_subtitles({SubdlStub::subtitle("pack", "Breaking.Bad.S05.BluRay", names)});
        fixture.stub.replies.insert(
            SubdlStub::download_path("pack"),
            {SubdlStub::zip({{"Season 5/Breaking.Bad.S05E13.srt", kTime + "Thirteen\n"},
                             {"Season 5/Breaking.Bad.S05E14.srt", kTime + "Fourteen\n"}})});
        SubtitleSearchViewModel search;
        QSignalSpy installed(&search, &SubtitleSearchViewModel::installed);
        fixture.open(search);
        QTRY_COMPARE(search.state(), "files");
        QCOMPARE(column(search, "name"), QStringList{names[1]});
        QCOMPARE(column(search, "suggested"), QStringList{"true"});
        QVERIFY(column(search, "detail").first().contains("From Breaking.Bad.S05.BluRay"));
        search.download(0);
        QTRY_COMPARE(installed.size(), 1);
        QCOMPARE(read_file(installed.first().at(0).toUrl().toLocalFile()), kTime + "Fourteen\n");
        search.setShowAll(true);
        search.download(int(column(search, "name").indexOf(names[0])));
        QCOMPARE(installed.size(), 2);
        QCOMPARE(fixture.downloads(), 1);
    }

    void the_profile_picks_the_site_and_the_switch_changes_it() {
        Fixture fixture({});
        SubtitleSearchViewModel search;
        fixture.open(search);
        QCOMPARE(search.site_index(), 1);
        QCOMPARE(search.state(), "needsKey");
        QCOMPARE(search.settings_section(), "subdlSection");
        search.chooseSite(0);
        QCOMPARE(search.site_name(), "Jimaku");
        QCOMPARE(search.settings_section(), "jimakuSection");
        QVERIFY(!search.has_seasons());
        // For that search only.
        fixture.open(search);
        QCOMPARE(search.site_index(), 1);
        QVERIFY(niratan::test::use_profile(ContentLanguage::japanese));
        fixture.open(search);
        QCOMPARE(search.site_index(), 0);
        QVERIFY(fixture.stub.requests.isEmpty());
        QVERIFY(fixture.jimaku_stub.requests.isEmpty());
    }

    void a_switch_drops_what_the_other_site_still_answers() {
        Fixture fixture;
        fixture.stub.held = kSubtitles;
        SubtitleSearchViewModel search;
        fixture.open(search);
        QTRY_COMPARE(fixture.stub.count(kSubtitles), 1);
        search.chooseSite(0);
        QCOMPARE(search.state(), "needsKey");
        QTest::qWait(50);
        QCOMPARE(search.state(), "needsKey");
        QVERIFY(search.title().isEmpty());
    }

    void a_wait_ends_with_what_waits() {
        Fixture fixture;
        const auto busy =
            SubdlStub::Reply{R"({"error":"service_busy"})", 429, "retry-after: 1.5\r\n"};
        fixture.stub.replies.insert(SubdlStub::download_path("a1"), busy);
        auto search = std::make_unique<SubtitleSearchViewModel>();
        fixture.open(*search);
        QTRY_COMPARE(search->state(), "files");
        search->download(0);
        QTRY_VERIFY(fixture.account->client().waiting());
        search.reset();
        QVERIFY(!fixture.account->client().waiting());

        auto season = std::make_unique<SubtitleSeasonViewModel>();
        season->open({fixture.video});
        write_file(fixture.video, "video");
        season->open({fixture.video});
        QTRY_COMPARE(season->state(), "files");
        QTRY_VERIFY(season->activity().isEmpty());
        season->download();
        QTRY_VERIFY(season->activity().startsWith("Waiting for SubDL"));
        season.reset();
        QVERIFY(!fixture.account->client().waiting());

        // Also while the site is still being asked.
        fixture.stub.replies.insert(kSubtitles, busy);
        season = std::make_unique<SubtitleSeasonViewModel>();
        season->open({fixture.video});
        QTRY_VERIFY(fixture.account->client().waiting());
        season.reset();
        QTest::qWait(20);
        QVERIFY(fixture.saved().isEmpty());
    }

    void one_pack_serves_a_season_with_one_download() {
        Fixture fixture;
        const auto videos = fixture.season(6);
        QStringList names;
        std::vector<std::pair<QByteArray, QByteArray>> entries;
        for (int episode = 1; episode <= 6; ++episode) {
            names.append(numbered("Breaking.Bad.S05E%1.srt", episode));
            entries.emplace_back(names.last().toUtf8(), kTime + QByteArray::number(episode) + "\n");
        }
        fixture.stub.set_works(breaking_bad(5, 1), {breaking_bad()});
        fixture.subtitles = {};
        fixture.add_single("s1", "Breaking.Bad.S05E01.WEB");
        fixture.subtitles.append(SubdlStub::subtitle("pack", "Breaking.Bad.S05.BluRay", names));
        fixture.stub.set_subtitles(fixture.subtitles);
        fixture.stub.replies.insert(SubdlStub::download_path("pack"), {SubdlStub::zip(entries)});
        SubtitleSeasonViewModel season;
        open_season(season, videos);
        QCOMPARE(season.seasons(), QStringList{"Breaking Bad Season 5"});
        QCOMPARE(season.ticked_count(), 6);
        // Planning costs searches only.
        QCOMPARE(fixture.downloads(), 0);
        season.download();
        QTRY_COMPARE(season.state(), "finished");
        QCOMPARE(season.summary(), "6 saved");
        QCOMPARE(fixture.downloads(), 1);
        QCOMPARE(read_file(fixture.folder + "/Breaking.Bad.S05E04.WEB.en.srt"), kTime + "4\n");
        season.planAgain();
        QCOMPARE(season.ticked_count(), 0);
    }

    void a_pack_as_the_site_has_it_serves_the_season() {
        Fixture fixture;
        const auto videos = fixture.season(3);
        const QString release = "Breaking.Bad.S05.WEB";
        fixture.stub.set_works(breaking_bad(5, 1), {breaking_bad()});
        fixture.stub.set_subtitles({SubdlStub::recorded_pack("pack", release, 3)});
        std::vector<std::pair<QByteArray, QByteArray>> entries;
        for (int episode = 0; episode <= 3; ++episode) {
            entries.emplace_back(SubdlStub::recorded_name(release, episode).toUtf8(),
                                 kTime + QByteArray::number(episode) + "\n");
        }
        fixture.stub.replies.insert(SubdlStub::download_path("pack"), {SubdlStub::zip(entries)});
        SubtitleSeasonViewModel season;
        open_season(season, videos);
        QCOMPARE(season.ticked_count(), 3);
        season.download();
        QTRY_COMPARE(season.state(), "finished");
        QCOMPARE(season.summary(), "3 saved");
        QCOMPARE(fixture.downloads(), 1);
        QCOMPARE(read_file(fixture.folder + "/Breaking.Bad.S05E02.WEB.en.srt"), kTime + "2\n");
    }

    void a_broken_pack_is_not_paid_for_twice() {
        Fixture fixture;
        const auto videos = fixture.season(3);
        fixture.stub.set_works(breaking_bad(5, 1), {breaking_bad()});
        fixture.stub.set_subtitles({SubdlStub::subtitle(
            "pack", "Breaking.Bad.S05.BluRay",
            {"Breaking.Bad.S05E01.srt", "Breaking.Bad.S05E02.srt", "Breaking.Bad.S05E03.srt"})});
        fixture.stub.replies.insert(SubdlStub::download_path("pack"), {"Rar!\x1a\x07"});
        SubtitleSeasonViewModel season;
        open_season(season, videos);
        season.download();
        QTRY_COMPARE(season.state(), "finished");
        QCOMPARE(season.summary(), "0 saved · 3 failed");
        QVERIFY(season.rows()->rows().at(2).detail.contains("could not be opened"));
        QCOMPARE(fixture.downloads(), 1);
        QVERIFY(!season.stopped());
        QVERIFY(fixture.saved().isEmpty());
    }

    void a_used_up_day_ends_the_run_and_can_be_continued() {
        Fixture fixture;
        const auto videos = fixture.season(5);
        fixture.stub.set_works(breaking_bad(5, 1), {breaking_bad()});
        fixture.subtitles = {};
        for (int episode = 1; episode <= 5; ++episode) {
            fixture.add_single(QStringLiteral("e%1").arg(episode),
                               numbered("Breaking.Bad.S05E%1.WEB", episode));
        }
        const auto third = SubdlStub::download_path("e3");
        const auto good = fixture.stub.replies.value(third);
        fixture.stub.replies.insert(third, {kQuota, 429, "retry-after: 40000\r\n"});
        SubtitleSeasonViewModel season;
        open_season(season, videos);
        QCOMPARE(season.ticked_count(), 5);
        season.download();
        QTRY_COMPARE(season.state(), "finished");
        QVERIFY(season.stopped());
        QCOMPARE(season.summary(), "2 saved · 3 not downloaded");
        QVERIFY(season.notice().contains("limit is used up"));
        QCOMPARE(fixture.saved(),
                 (QStringList{"Breaking.Bad.S05E01.WEB.en.srt", "Breaking.Bad.S05E02.WEB.en.srt"}));
        // Nothing behind it was tried.
        QCOMPARE(fixture.downloads(), 3);

        fixture.stub.replies.insert(third, good);
        season.continueDownload();
        QTRY_COMPARE(season.state(), "finished");
        QVERIFY(!season.stopped());
        QCOMPARE(season.summary(), "3 saved");
        QVERIFY(season.notice().isEmpty());
        QCOMPARE(fixture.saved().size(), 5);
        QCOMPARE(fixture.downloads(), 6);

        // Another day: what is there is not ticked again.
        QVERIFY(QFile::remove(fixture.folder + "/Breaking.Bad.S05E04.WEB.en.srt"));
        SubtitleSeasonViewModel later;
        open_season(later, videos);
        QCOMPARE(later.ticked_count(), 1);
    }

    // What SubDL says of a file is no certainty; an episode left out of the
    // season's list is asked for by itself.
    void a_season_ticks_only_what_the_names_say() {
        Fixture fixture;
        const auto videos = fixture.season(3);
        fixture.stub.set_works(breaking_bad(5, 1), {breaking_bad()});
        fixture.subtitles = {};
        fixture.add_single("e1", "Breaking.Bad.S05E01.WEB");
        auto unnamed = SubdlStub::subtitle("e2", "Breaking Bad new subtitles", {"English.srt"});
        unnamed.insert("season", 5);
        unnamed.insert("episode", 2);
        const auto episode = [](int number) {
            return kSubtitles +
                QStringLiteral("?sd_id=1234&type=tv&languages=en&unpack=1&subs_per_page=30"
                               "&season=5&episode=%1")
                    .arg(number);
        };
        fixture.stub.replies.insert(episode(2),
                                    {SubdlStub::json({{"subtitles", QJsonArray{unnamed}}})});
        fixture.stub.replies.insert(
            episode(3),
            {SubdlStub::json(
                {{"subtitles",
                  QJsonArray{SubdlStub::subtitle("e3", "Breaking.Bad.S05E03.WEB")}}})});
        SubtitleSeasonViewModel season;
        open_season(season, videos);
        const auto& rows = season.rows()->rows();
        QVERIFY(rows.at(0).ticked);
        QCOMPARE(rows.at(1).file, "Breaking Bad new subtitles.srt");
        QVERIFY(!rows.at(1).ticked);
        QVERIFY(rows.at(1).detail.contains("SubDL takes it for this episode"));
        QVERIFY(rows.at(2).ticked);
    }
};

QTEST_GUILESS_MAIN(SubdlTest)
#include "tst_subdl.moc"
