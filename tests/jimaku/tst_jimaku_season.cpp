// SPDX-License-Identifier: GPL-3.0-or-later
//
// The subtitles of a season against a local stand-in for Jimaku: what is
// planned, that nothing is written before the download, and the run itself.

#include "jimaku_stub.h"
#include "viewmodels/subtitles/subtitle_season_view_model.h"
#include "../support/file_io.h"
#include "../support/zip_archive.h"
#include "../viewmodels/data_root.h"

#include <QDir>
#include <QSignalSpy>
#include <QTest>

#include <vector>

#include "services/jimaku/jimaku_account.h"
#include "services/player/playback_history.h"

using namespace niratan::jimaku;
using niratan::player::PlaybackHistory;
using niratan::player::SubtitleSelection;
using niratan::test::JimakuStub;
using niratan::test::read_file;
using niratan::test::TempDataRoot;
using niratan::test::write_file;
using niratan::viewmodels::SeasonRow;
using niratan::viewmodels::SubtitleSeasonViewModel;
using Progress = SeasonRow::Progress;

namespace {

const QByteArray kSrt = "1\n00:00:01,000 --> 00:00:02,000\n星\n";
const auto kFiles = QStringLiteral("/api/entries/7/files");
const auto kDownloads = QStringLiteral("/entry/7/download/");

QByteArray numbered(const char* pattern, int number) {
    return QString::fromUtf8(pattern).arg(number, 2, 10, QChar(u'0')).toUtf8();
}

QByteArray pack_of(const std::vector<std::pair<const char*, std::string_view>>& entries) {
    const QTemporaryDir dir;
    niratan::test::write_zip(dir.filePath("p.zip").toStdString(), entries);
    return read_file(dir.filePath("p.zip"));
}

struct Fixture {
    TempDataRoot data;
    JimakuStub stub;
    std::shared_ptr<Account> account = Account::shared(stub.url());
    QString folder = data.path() + "/Shirokuma Cafe";
    QStringList videos;
    SubtitleSeasonViewModel season;

    explicit Fixture(int count, const char* pattern = "Shirokuma Cafe - %1.mkv") {
        QDir().mkpath(folder);
        account->store().key_file().save("valid");
        stub.replies.insert("/api/entries/search", {"[]"});
        stub.replies.insert("/api/entries/search?query=Shirokuma Cafe&anime=true",
                            {R"([{"id":7,"name":"Shirokuma Cafe","flags":{"anime":true}}])"});
        for (int episode = 1; episode <= count; ++episode) {
            videos.append(folder + u'/' + QString::fromUtf8(numbered(pattern, episode)));
            write_file(videos.last(), "video");
        }
    }

    void set_files(const char* pattern, int from, int to, const QList<QByteArray>& more = {}) {
        QList<QByteArray> names = more;
        for (int episode = from; episode <= to; ++episode) {
            names.append(numbered(pattern, episode));
        }
        stub.set_files(names, kSrt);
    }

    // Opened, with everything looked up.
    void open() {
        season.open(videos);
        QTRY_COMPARE_WITH_TIMEOUT(season.state(), "files", 10000);
        QTRY_VERIFY_WITH_TIMEOUT(season.activity().isEmpty(), 20000);
    }

    QStringList files() const {
        return QDir(folder).entryList({"*.srt", "*.ass", ".*"}, QDir::Files);
    }
    QList<bool> ticks() {
        QList<bool> result;
        for (const auto& row : season.rows()->rows()) {
            result.append(row.ticked);
        }
        return result;
    }
    int saved() {
        return int(
            std::ranges::count(season.rows()->rows(), Progress::saved, &SeasonRow::progress));
    }
};

}  // namespace

class JimakuSeasonTest : public QObject {
    Q_OBJECT

   private slots:
    void nothing_is_written_before_the_download() {
        Fixture fixture(3);
        fixture.set_files("Shirokuma Cafe - %1.ja.srt", 1, 3);
        QVERIFY(write_file(fixture.folder + "/Shirokuma Cafe - 02.ja.srt", "own"));
        fixture.open();
        QCOMPARE(fixture.season.ticked_count(), 2);
        QCOMPARE(fixture.ticks(), (QList{true, false, true}));
        QCOMPARE(fixture.files().size(), 1);

        fixture.season.setTicked(1, true);
        fixture.season.setTicked(2, false);
        fixture.season.download();
        QTRY_COMPARE(fixture.season.state(), "finished");
        QCOMPARE(fixture.files(),
                 (QStringList{"Shirokuma Cafe - 01.ja.srt", "Shirokuma Cafe - 02.ja.2.srt",
                              "Shirokuma Cafe - 02.ja.srt"}));
        QCOMPARE(read_file(fixture.folder + "/Shirokuma Cafe - 02.ja.srt"), "own");
        const auto history = PlaybackHistory::at_data_root();
        QCOMPARE(history.subtitle_selection(fixture.videos[1]),
                 SubtitleSelection(fixture.folder + "/Shirokuma Cafe - 02.ja.2.srt"));
        QCOMPARE(history.subtitle_selection(fixture.videos[2]), std::nullopt);

        // Planned again, the two have their subtitles.
        fixture.season.planAgain();
        QCOMPARE(fixture.ticks(), (QList{false, false, true}));
    }

    // Numbered on from a season before, so Jimaku has to be asked about each.
    void a_long_season_stays_within_the_limit() {
        Fixture fixture(26);
        fixture.stub.burst = 5;
        fixture.stub.refill = 40;
        fixture.set_files("Shirokuma Cafe - %1.ja.srt", 27, 52);
        for (int episode = 1; episode <= 26; ++episode) {
            fixture.stub.replies.insert(
                kFiles + QStringLiteral("?episode=%1").arg(episode),
                {"[" + fixture.stub.file(numbered("Shirokuma Cafe - %1.ja.srt", episode + 26)) +
                 "]"});
        }
        bool waited = false;
        connect(&fixture.season, &SubtitleSeasonViewModel::activityChanged, this,
                [&] { waited = waited || fixture.season.activity().startsWith("Waiting"); });
        fixture.open();
        QVERIFY(waited);
        QCOMPARE(fixture.stub.count(kFiles), 27 + fixture.stub.refused);
        QCOMPARE(fixture.season.notice(), QString());
        // Jimaku's word is no certainty.
        QCOMPARE(fixture.season.ticked_count(), 0);
        fixture.season.tickAll(true);
        QCOMPARE(fixture.season.ticked_count(), 26);
        fixture.season.download();
        QTRY_COMPARE_WITH_TIMEOUT(fixture.season.state(), "finished", 20000);
        QCOMPARE(fixture.saved(), 26);
        QCOMPARE(fixture.files().size(), 26);
        QCOMPARE(fixture.season.summary(), "26 saved");
    }

    void a_gap_is_filled_from_a_pack_read_once() {
        Fixture fixture(4);
        fixture.set_files(
            "[A] Shirokuma Cafe - %1.ja.srt", 1, 2,
            {"Shirokuma Cafe (01-03).zip", "Shirokuma Cafe (05-08).zip", "Shirokuma Cafe.en.zip"});
        const auto pack = kDownloads + "Shirokuma Cafe (01-03).zip";
        fixture.stub.replies.insert(pack,
                                    {pack_of({{"01.ja.srt", std::string_view(kSrt)},
                                              {"02.ja.srt", std::string_view(kSrt)},
                                              {"03.ja.srt", std::string_view(kSrt)}})});
        fixture.open();
        const auto file = [&](int row) { return fixture.season.rows()->rows().at(row).file; };
        QCOMPARE(file(2), "03.ja.srt");
        QCOMPARE(file(3), QString());
        QCOMPARE(fixture.ticks(), (QList{true, true, true, false}));
        // The pack serves most of the season.
        QCOMPARE(fixture.season.releases().at(fixture.season.release_index()),
                 "Shirokuma Cafe (01-03).zip");
        fixture.season.chooseRelease(1);
        QCOMPARE(file(0), "[A] Shirokuma Cafe - 01.ja.srt");
        QCOMPARE(file(2), "03.ja.srt");
        QVERIFY(fixture.season.rows()->rows().at(2).detail.contains("From Shirokuma"));
        fixture.season.download();
        QTRY_COMPARE(fixture.season.state(), "finished");
        QCOMPARE(fixture.saved(), 3);
        QCOMPARE(fixture.stub.count(pack), 1);
        QCOMPARE(fixture.stub.count(kDownloads + "Shirokuma Cafe (05-08).zip"), 0);
        QCOMPARE(fixture.stub.count(kDownloads + "Shirokuma Cafe.en.zip"), 0);
    }

    void a_failure_is_named_and_can_be_tried_again() {
        Fixture fixture(3);
        fixture.set_files("Shirokuma Cafe - %1.ja.srt", 1, 3);
        const auto second = kDownloads + "Shirokuma Cafe - 02.ja.srt";
        fixture.stub.replies.insert(second, {"<html>", 200});
        fixture.open();
        fixture.season.download();
        QTRY_COMPARE(fixture.season.state(), "finished");
        QCOMPARE(fixture.season.summary(), "2 saved · 1 failed");
        const auto& row = fixture.season.rows()->rows().at(1);
        QCOMPARE(row.progress, Progress::failed);
        QVERIFY(row.detail.contains("no subtitles"));
        QCOMPARE(fixture.files().size(), 2);

        fixture.stub.replies.insert(second, {kSrt});
        fixture.season.continueDownload();
        QTRY_COMPARE(fixture.season.state(), "finished");
        QCOMPARE(fixture.saved(), 3);
        QCOMPARE(fixture.stub.count(kDownloads + "Shirokuma Cafe - 01.ja.srt"), 1);
    }

    void closing_stops_the_run_and_keeps_what_is_saved() {
        Fixture fixture(3);
        fixture.set_files("Shirokuma Cafe - %1.ja.srt", 1, 3);
        fixture.stub.held = kDownloads + "Shirokuma Cafe - 02.ja.srt";
        fixture.open();
        fixture.season.download();
        QTRY_COMPARE(fixture.stub.count(fixture.stub.held), 1);
        fixture.season.close();
        QCOMPARE(fixture.season.state(), "idle");
        QTest::qWait(50);
        QCOMPARE(fixture.files(), QStringList{"Shirokuma Cafe - 01.ja.srt"});
        QCOMPARE(fixture.stub.count(kDownloads + "Shirokuma Cafe - 03.ja.srt"), 0);
    }

    // The same names in two folders, and an entry for the first season only.
    void season_folders_never_share_files() {
        Fixture fixture(0);
        for (const auto* folder : {"Season 1", "Season 2", "Specials"}) {
            QVERIFY(QDir(fixture.folder).mkpath(folder));
            for (int episode = 1; episode <= 2; ++episode) {
                fixture.videos.append(
                    fixture.folder + u'/' + QString::fromLatin1(folder) + u'/' +
                    QString::fromUtf8(numbered("Shirokuma Cafe - %1.mkv", episode)));
                QVERIFY(write_file(fixture.videos.last(), "video"));
            }
        }
        fixture.set_files("Shirokuma Cafe - %1.ja.srt", 1, 2);
        fixture.open();
        QCOMPARE(fixture.season.seasons(), (QStringList{"Shirokuma Cafe", "Shirokuma Cafe 2"}));
        // Those of the first season, then the specials.
        QCOMPARE(fixture.ticks(), (QList{true, true, false, false}));
        fixture.season.download();
        QTRY_COMPARE(fixture.season.state(), "finished");
        const auto saved = [&](const QString& folder) {
            return QDir(fixture.folder + u'/' + folder).entryList({"*.srt"}).size();
        };
        QCOMPARE(saved("Season 1"), 2);
        QCOMPARE(saved("Season 2") + saved("Specials"), 0);

        // Picking the first season's entry for the second ticks nothing.
        fixture.season.open(fixture.videos.mid(2, 2));
        QTRY_COMPARE(fixture.season.state(), "choosing");
        fixture.season.search("Shirokuma Cafe");
        QTRY_COMPARE(fixture.season.candidates().size(), 1);
        fixture.season.chooseEntry(0);
        QTRY_COMPARE(fixture.season.state(), "files");
        QCOMPARE(fixture.season.ticked_count(), 0);
        QCOMPARE(fixture.season.rows()->rows().at(0).file, "Shirokuma Cafe - 01.ja.srt");
    }

    // The same title from two years, with an entry each.
    void a_year_decides_between_two_series() {
        Fixture fixture(0);
        const auto open = [&](const QString& name) {
            const QString video = fixture.folder + u'/' + name;
            QVERIFY(write_file(video, "video"));
            fixture.season.open({video});
            QTRY_VERIFY(fixture.season.state() == "choosing" || fixture.season.state() == "files");
        };
        const auto entries = [&](const QByteArray& list) {
            fixture.stub.replies.insert("/api/entries/search?query=Urusei Yatsura&anime=true",
                                        {"[" + list + "]"});
        };
        const QByteArray old = R"({"id":7,"name":"Urusei Yatsura","flags":{"anime":true}})";
        const QByteArray recent =
            R"J({"id":8,"name":"Urusei Yatsura (2022)","flags":{"anime":true}})J";
        fixture.set_files("Urusei Yatsura - %1.ja.srt", 1, 1);
        fixture.stub.replies.insert("/api/entries/7", {old});
        fixture.stub.replies.insert("/api/entries/8", {recent});
        fixture.stub.replies.insert("/api/entries/8/files", {"[]"});

        // Only the old one is there: the year does not fit, so the user is asked.
        entries(old);
        open("Urusei Yatsura (2022) - 01.mkv");
        QCOMPARE(fixture.season.state(), "choosing");
        // Without a year it is taken as before.
        open("Urusei Yatsura - 01.mkv");
        QCOMPARE(fixture.season.state(), "files");
        QCOMPARE(fixture.season.ticked_count(), 1);

        entries(old + "," + recent);
        open("Urusei Yatsura (2022) - 01.mkv");
        QCOMPARE(fixture.season.title(), "Urusei Yatsura (2022)");
        open("Urusei Yatsura - 01.mkv");
        QCOMPARE(fixture.season.state(), "choosing");
        fixture.season.chooseEntry(0);
        QTRY_COMPARE(fixture.season.state(), "files");
        // That choice holds for the title without a year, and for it alone.
        open("Urusei Yatsura - 01.mkv");
        QCOMPARE(fixture.season.title(), "Urusei Yatsura");
        open("Urusei.Yatsura.2022.S01E01.mkv");
        QCOMPARE(fixture.season.title(), "Urusei Yatsura (2022)");
        // A lone entry of some year is not taken for a video that states none.
        entries(recent);
        open("Urusei Yatsura (1981) - 01.mkv");
        QCOMPARE(fixture.season.state(), "choosing");
        // Picking the wrong year by hand ticks nothing.
        fixture.stub.replies.insert(
            "/api/entries/8/files",
            {"[" + fixture.stub.file("Urusei Yatsura S01E01.ja.srt") + "]"});
        fixture.season.chooseEntry(0);
        QTRY_COMPARE(fixture.season.state(), "files");
        QCOMPARE(fixture.season.ticked_count(), 0);

        const QString both = fixture.folder + "/Urusei Yatsura ";
        fixture.season.open({both + "(1981) - 01.mkv", both + "(2022) - 01.mkv"});
        QCOMPARE(fixture.season.seasons(),
                 (QStringList{"Urusei Yatsura (1981)", "Urusei Yatsura (2022)"}));
    }

    void a_wait_ends_with_what_waits() {
        Fixture fixture(3);
        fixture.set_files("Shirokuma Cafe - %1.ja.srt", 1, 1, {"Shirokuma Cafe (01-03).zip"});
        fixture.stub.replies.insert(kDownloads + "Shirokuma Cafe (01-03).zip",
                                    {"{}", 429, "retry-after: 60\r\n"});
        auto season = std::make_unique<SubtitleSeasonViewModel>();
        season->open(fixture.videos);
        QTRY_VERIFY(season->activity().startsWith("Waiting"));
        season.reset();
        QVERIFY(!fixture.account->client().waiting());
    }

    void a_wait_ends_with_its_run() {
        Fixture fixture(3);
        fixture.set_files("Shirokuma Cafe - %1.ja.srt", 1, 3);
        fixture.stub.replies.insert(kDownloads + "Shirokuma Cafe - 01.ja.srt",
                                    {"{}", 429, "retry-after: 60\r\n"});
        auto season = std::make_unique<SubtitleSeasonViewModel>();
        season->open(fixture.videos);
        QTRY_COMPARE(season->state(), "files");
        season->download();
        QTRY_VERIFY(season->activity().startsWith("Waiting"));
        season.reset();
        QVERIFY(!fixture.account->client().waiting());
        QVERIFY(fixture.files().isEmpty());
    }

    void every_tick_is_changed_in_one_go() {
        Fixture fixture(26);
        fixture.set_files("Shirokuma Cafe - %1.ja.srt", 1, 26);
        fixture.open();
        const QSignalSpy planned(&fixture.season, &SubtitleSeasonViewModel::planChanged);
        fixture.season.tickAll(false);
        QCOMPARE(fixture.season.ticked_count(), 0);
        QCOMPARE(planned.size(), 1);
    }

    void seasons_are_shown_one_at_a_time() {
        Fixture fixture(2);
        for (const auto* name : {"Shirokuma Cafe S2 - 01.mkv", "Shirokuma Cafe - 09.mkv"}) {
            fixture.videos.append(fixture.folder + u'/' + QString::fromLatin1(name));
        }
        QVERIFY(write_file(fixture.videos[2], "video"));
        fixture.set_files("Shirokuma Cafe - %1.ja.srt", 1, 9);
        fixture.open();
        QCOMPARE(fixture.season.seasons(), (QStringList{"Shirokuma Cafe", "Shirokuma Cafe 2"}));
        // The last is listed by the library but no longer there.
        QCOMPARE(fixture.ticks(), (QList{true, true, false}));
        fixture.season.tickAll(true);
        QCOMPARE(fixture.season.ticked_count(), 2);
        fixture.season.chooseSeason(1);
        QTRY_COMPARE(fixture.season.state(), "choosing");
    }
};

QTEST_GUILESS_MAIN(JimakuSeasonTest)
#include "tst_jimaku_season.moc"
