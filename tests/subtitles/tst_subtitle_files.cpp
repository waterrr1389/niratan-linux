// SPDX-License-Identifier: GPL-3.0-or-later
//
// Choosing, unpacking, checking and saving a downloaded subtitle.

#include "services/subtitles/subtitle_archive.h"
#include "services/subtitles/subtitle_install.h"
#include "services/subtitles/subtitle_match.h"
#include "../support/file_io.h"
#include "../support/zip_archive.h"

#include <QDir>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

#include <array>
#include <string>
#include <vector>

using namespace niratan::subtitles;
using niratan::test::read_file;
using niratan::test::write_file;

namespace {

const auto kJa = QStringLiteral("ja");
const QByteArray kSrt = "1\n00:00:01,000 --> 00:00:02,000\n星が見える\n";
const QByteArray kOther = "1\n00:00:01,000 --> 00:00:02,000\n月が見える\n";
// 星が見える in Shift-JIS.
const QByteArray kShiftJis =
    "1\n00:00:01,000 --> 00:00:02,000\n" + QByteArray::fromHex("90af82aa8ca982a682e9") + "\n";

Wanted wanted(std::optional<int> episode, std::optional<int> season = {}) {
    return {.episode = episode, .season = season, .extra = {}, .language = kJa, .release = {}};
}

QStringList picked(const QStringList& names, const Matched& matched) {
    QStringList result;
    for (const auto index : matched.files) {
        result.append(names.at(index));
    }
    return result;
}

QByteArray zip_of(const std::vector<std::pair<const char*, std::string_view>>& entries) {
    const QTemporaryDir dir;
    const auto path = dir.filePath("pack.zip");
    return niratan::test::write_zip(path.toStdString(), entries) ? read_file(path) : QByteArray();
}

// A folder with a video, and a data root beside it.
struct Fixture {
    QTemporaryDir dir;
    QString folder = dir.filePath("Show");
    QString video = folder + "/Show - 05.mkv";
    std::filesystem::path data = dir.filePath("data").toStdString();

    Fixture() { QDir().mkpath(folder); }
    ~Fixture() { set_writable(true); }

    void set_writable(bool writable) const {
        auto mode = QFile::ReadOwner | QFile::ExeOwner;
        QFile::setPermissions(folder, writable ? mode | QFile::WriteOwner : mode);
    }

    Installed install(const QByteArray& bytes, const QString& name = "x.srt") const {
        return install_subtitle(check_subtitle(bytes, name, 0), video, kJa,
                                subtitle_folders(video, data));
    }

    QStringList files() const {
        return QDir(folder).entryList(QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot);
    }
};

}  // namespace

class SubtitleFilesTest : public QObject {
    Q_OBJECT

   private slots:
    void names_say_which_episode_data() {
        QTest::addColumn<QString>("name");
        QTest::addColumn<int>("first");
        QTest::addColumn<int>("last");
        QTest::newRow("dash") << "[Group] Show - 05 [1080p].ja.srt" << 5 << 5;
        QTest::newRow("scene") << "Show.S02E05.1080p.WEBRip.Netflix.ja[cc].srt" << 5 << 5;
        QTest::newRow("scene and title") << "Show.S01E05.星.WEBRip.Netflix.ja[cc].srt" << 5 << 5;
        QTest::newRow("Japanese") << "ショー 第05話.ass" << 5 << 5;
        QTest::newRow("number alone") << "05.srt" << 5 << 5;
        QTest::newRow("number and language") << "05.ja.srt" << 5 << 5;
        QTest::newRow("bracketed") << "[Group][Show][05][BDRip].ass" << 5 << 5;
        QTest::newRow("range") << "[Group] Show - 05-06.srt" << 5 << 6;
        QTest::newRow("scene range") << "Show.S01E05-E06.srt" << 5 << 6;
        QTest::newRow("pack") << "Show (01-12).zip" << 1 << 12;
        QTest::newRow("version") << "Show - 05v2.srt" << 5 << 5;
        QTest::newRow("none") << "Show Movie.ja.srt" << -1 << -1;
        QTest::newRow("date") << "Show 2024-01-05.srt" << -1 << -1;
    }

    void names_say_which_episode() {
        QFETCH(QString, name);
        QFETCH(int, first);
        QFETCH(int, last);
        const auto range = facts_of(name).episodes;
        QCOMPARE(range ? range->first : -1, first);
        QCOMPARE(range ? range->last : -1, last);
    }

    void names_say_which_language_data() {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QStringList>("languages");
        QTest::newRow("suffix") << "Show - 05.ja.srt" << QStringList{"ja"};
        QTest::newRow("captions") << "Show.WEBRip.Netflix.ja[cc].srt" << QStringList{"ja"};
        QTest::newRow("region") << "Show.pt-BR.srt" << QStringList{"pt"};
        QTest::newRow("bracket") << "[Group] Show - 05 [JPN].ass" << QStringList{"ja"};
        QTest::newRow("word") << "Show 日本語.srt" << QStringList{"ja"};
        QTest::newRow("two") << "[Group] Show - 05 [CHS_JP].ass" << QStringList{"zh", "ja"};
        QTest::newRow("English") << "Show - 05.eng.srt" << QStringList{"en"};
        QTest::newRow("none") << "[Group] Show - 05 [1080p].srt" << QStringList();
        QTest::newRow("a title is no mark") << "Ja Nai.05.srt" << QStringList();
    }

    void names_say_which_language() {
        QFETCH(QString, name);
        QFETCH(QStringList, languages);
        QCOMPARE(facts_of(name).languages, languages);
    }

    void the_wanted_language_comes_first() {
        const QStringList names{"a - 05.en.srt", "b - 05.srt", "c - 05 [CHS_JP].ass",
                                "d - 05.ja.srt", "e - 04.ja.srt"};
        const auto matched = match_files(names, wanted(5));
        QCOMPARE(matched.match, Match::exact);
        QCOMPARE(picked(names, matched), (QStringList{names[3], names[2], names[1], names[0]}));
        QCOMPARE(suggested_file(names, matched, wanted(5)), 3);

        auto english = wanted(5);
        english.language = QStringLiteral("en");
        QCOMPARE(picked(names, match_files(names, english)).first(), names[0]);
    }

    void an_unmarked_file_is_shown_but_not_suggested() {
        const QStringList names{"Show - 05.srt", "Show - 05.en.srt"};
        const auto matched = match_files(names, wanted(5));
        QCOMPARE(matched.files.size(), 2);
        QCOMPARE(suggested_file(names, matched, wanted(5)), std::nullopt);
    }

    void another_episode_is_never_offered() {
        QStringList names;
        for (int episode = 13; episode <= 24; ++episode) {
            names.append(QStringLiteral("Show - %1.ja.srt").arg(episode));
        }
        const auto matched = match_files(names, wanted(5));
        QCOMPARE(matched, (Matched{Match::conflict, {}}));
        QCOMPARE(suggested_file(names, matched, wanted(5)), std::nullopt);
        QVERIFY(numbering_unclear(names));
    }

    void files_without_numbers_are_left_to_the_user() {
        const QStringList names{"Show.ja.srt", "Show.zip"};
        const auto matched = match_files(names, wanted(5));
        QCOMPARE(matched, (Matched{Match::all, {0}}));
        QCOMPARE(suggested_file(names, matched, wanted(5)), std::nullopt);
        // A film has no episode to be wrong about.
        QCOMPARE(suggested_file(names, match_files(names, wanted({})), wanted({})), 0);
        QCOMPARE(match_files({"Show.zip", "readme.txt"}, wanted(5)).match, Match::none);
    }

    void another_season_comes_last_and_is_not_suggested() {
        const QStringList names{"Show.S01E05.ja.srt", "Show.S02E05.srt"};
        const auto matched = match_files(names, wanted(5, 2));
        QCOMPARE(matched.files, (QList<qsizetype>{1, 0}));
        QCOMPARE(suggested_file(names, matched, wanted(5, 2)), std::nullopt);
    }

    // What is offered first for a video, by both names; "" leaves it to the user.
    void only_the_right_season_and_kind_is_suggested_data() {
        QTest::addColumn<QString>("video");
        QTest::addColumn<QStringList>("names");
        QTest::addColumn<QString>("suggested");
        const auto row = [](const char* tag, const char* video, const QStringList& names,
                            const QString& suggested = {}) {
            QTest::newRow(tag) << QString::fromUtf8(video) << names << suggested;
        };
        row("season and episode", "Show S2 - 05.mkv", {"Show.S01E05.ja.srt", "Show.S02E05.ja.srt"},
            "Show.S02E05.ja.srt");
        row("season with a dash", "Show S2 - 05.mkv",
            {"Show S1 - 05.ja.srt", "Show S2 - 05.ja.srt"}, "Show S2 - 05.ja.srt");
        row("half", "Show - 05.mkv", {"Show - 05.5.ja.srt", "Show - 05.ja.srt"},
            "Show - 05.ja.srt");
        row("OVA of the same number", "Show - 05.mkv", {"Show - OVA 05.ja.srt", "Show - 05.ass"});
        row("no season is the first", "Show - 05.mkv", {"Show.S02E05.ja.srt"});
        row("first season", "Show - 05.mkv", {"Show.S01E05.ja.srt"}, "Show.S01E05.ja.srt");
        row("season words", "Show 2nd Season - 05.mkv",
            {"Show Season 1 - 05.ja.srt", "Show Season 2 - 05.ja.srt"},
            "Show Season 2 - 05.ja.srt");
        row("Japanese season", "ショー 第二期 第05話.mkv",
            {"ショー 第1期 第05話.ja.srt", "ショー 第2期 第05話.ja.srt"},
            "ショー 第2期 第05話.ja.srt");
        row("season as a number", "Takagi-san 2 - 03.mkv",
            {"Takagi-san - 03.ja.srt", "Takagi-san.S02E03.ja.srt"}, "Takagi-san.S02E03.ja.srt");
        row("another season as a number", "Takagi-san - 03.mkv", {"Takagi-san 2 - 03.ja.srt"});
        row("season of the folder", "Show/Season 2/05.mkv",
            {"Show.S01E05.ja.srt", "Show.S02E05.ja.srt"}, "Show.S02E05.ja.srt");
        row("half with a season", "Show.S01E05.mkv", {"Show.S01E05.5.ja.srt"});
        row("half video", "Show - 05.5.mkv", {"Show - 05.ja.srt"});
        row("half video and file", "Show - 05.5.mkv", {"Show - 05.5.ja.srt"}, "Show - 05.5.ja.srt");
        row("OVA", "Show OVA 02.mkv", {"Show - 02.ja.srt", "Show OVA 02.ja.srt"},
            "Show OVA 02.ja.srt");
        row("OVA and creditless", "Show OVA 02.mkv", {"Show NCED 02.ja.srt"});
        row("specials", "Show.S01E05.mkv",
            {"Show.S00E05.ja.srt", "Show SP05.ja.srt", "Show NCOP 05.ja.srt",
             "Show Special 05.ja.srt"});
        row("film", "Show Movie.mkv", {"Show Movie.ja.srt"}, "Show Movie.ja.srt");
        row("film and episodes", "Show Movie.mkv", {"Show - 01.ja.srt"});
        row("86", "86 - 05.mkv", {"86 - 05.ja.srt"}, "86 - 05.ja.srt");
        row("100", "[A] Mob Psycho 100 - 05.mkv", {"Mob Psycho 100 - 05.ja.srt"},
            "Mob Psycho 100 - 05.ja.srt");
        row("22-7", "[A] 22-7 - 05.mkv", {"[A] 22-7 - 05.ja.srt", "[A] 22-7 - 07.ja.srt"},
            "[A] 22-7 - 05.ja.srt");
        row("second release", "Show - 05v2.mkv", {"Show - 05v2.ja.srt"}, "Show - 05v2.ja.srt");
        row("numbered on from the season before", "Show S2 - 13.mkv",
            {"Show - 13.ja.srt", "Show - 14.ja.srt"});
        row("folders of seasons", "Show S2 - 01.mkv", {"Season 1/01.ja.srt", "Season 2/01.ja.srt"},
            "Season 2/01.ja.srt");
        row("folders, season not stated", "Show - 01.mkv",
            {"Season 1/01.ja.srt", "Season 2/01.ja.srt"});
        row("folders without a season", "Show S2 - 01.mkv", {"A/01.ja.srt", "B/01.ja.srt"});
        row("one folder", "Show - 01.mkv", {"Show/01.ja.srt", "Show/02.ja.srt"}, "Show/01.ja.srt");
    }

    void only_the_right_season_and_kind_is_suggested() {
        QFETCH(QString, video);
        QFETCH(QStringList, names);
        QFETCH(QString, suggested);
        const auto want = wanted_for("/v/" + video, kJa);
        const auto file = suggested_file(names, match_files(names, want), want);
        QCOMPARE(file ? names.at(*file) : QString(), suggested);
    }

    void the_release_used_before_comes_first() {
        const QStringList names{"Show.S01E05.BluRay.Alpha.ja.srt",
                                "Show.S01E05.WEBRip.Beta.ja.srt"};
        auto want = wanted(5);
        QCOMPARE(match_files(names, want).files, (QList<qsizetype>{0, 1}));
        want.release = facts_of("Show.S01E04.WEBRip.Beta.ja.srt").release;
        QVERIFY(!want.release.isEmpty());
        QCOMPARE(match_files(names, want).files, (QList<qsizetype>{1, 0}));
        QCOMPARE(facts_of("[Beta] Show - 04.srt").release, "beta");
    }

    void clear_numbering_needs_no_second_question() {
        QVERIFY(!numbering_unclear({"Show - 01.srt", "Show - 02.srt", "Show.zip"}));
        QVERIFY(numbering_unclear({"Show - 01.srt", "Show.srt"}));
        QVERIFY(numbering_unclear({"Show - 01-02.srt"}));
    }

    void an_archive_lists_only_its_subtitles() {
        auto archive = SubtitleArchive::open(zip_of({{"Show/01.ja.srt", "one"},
                                                     {"../../02.ass", "two"},
                                                     {"__MACOSX/01.ja.srt", "x"},
                                                     {"Show/._01.ja.srt", "x"},
                                                     {"Show/readme.txt", "x"}}));
        QVERIFY(archive);
        QCOMPARE(archive->names(), (QStringList{"Show/01.ja.srt", "../../02.ass"}));
        QCOMPARE(archive->read(1), QByteArray("two"));
        QVERIFY(!SubtitleArchive::open("7z\xBC\xAF\x27\x1C"));
        QVERIFY(!SubtitleArchive::open("<html>"));
    }

    void an_archive_stays_within_its_limits() {
        const std::string large(4000, 'a');
        const QByteArray bytes = zip_of({{"1.srt", large}, {"2.srt", large}, {"3.srt", "small"}});
        // The compressed archive is far smaller than what it unpacks to.
        QVERIFY(bytes.size() < 1000);
        auto file_limit = SubtitleArchive::open(bytes, {.file_bytes = 3999});
        QVERIFY(file_limit);
        QCOMPARE(file_limit->read(0), std::nullopt);
        QCOMPARE(file_limit->read(2), QByteArray("small"));
        auto total_limit = SubtitleArchive::open(bytes, {.total_bytes = 5000});
        QVERIFY(total_limit);
        QVERIFY(total_limit->read(0));
        QCOMPARE(total_limit->read(1), std::nullopt);
        QVERIFY(!SubtitleArchive::open(bytes, {.entries = 2}));

        // An entry that states a smaller size than it holds.
        QByteArray lying = bytes;
        const QByteArray stated = QByteArray::fromHex("a00f0000");
        for (qsizetype at = lying.indexOf(stated); at >= 0; at = lying.indexOf(stated)) {
            lying.replace(at, stated.size(), QByteArray::fromHex("05000000"));
        }
        QVERIFY(lying != bytes);
        auto archive = SubtitleArchive::open(lying, {.file_bytes = 100});
        QVERIFY(archive);
        QCOMPARE(archive->read(0), std::nullopt);
    }

    void only_a_readable_subtitle_passes() {
        QCOMPARE(check_subtitle(kSrt, "a.srt", 0).problem, Problem::none);
        QCOMPARE(check_subtitle("<html>Not found</html>", "a.srt", 0).problem,
                 Problem::not_a_subtitle);
        QCOMPARE(check_subtitle({}, "a.srt", 0).problem, Problem::not_a_subtitle);
        QCOMPARE(check_subtitle(kSrt, "a.exe", 0).problem, Problem::not_a_subtitle);
        QCOMPARE(check_subtitle(kSrt, "../a.srt/../../b.SRT", 0).extension, "srt");
    }

    void a_subtitle_of_something_longer_is_refused() {
        const QByteArray season = "1\n00:00:01,000 --> 00:00:02,000\na\n\n"
                                  "2\n04:50:00,000 --> 04:50:02,000\nb\n";
        QCOMPARE(check_subtitle(season, "a.srt", 1440).problem, Problem::longer_than_video);
        QCOMPARE(check_subtitle(season, "a.srt", 0).problem, Problem::none);
        // A line that stays to the end of time says nothing about the others.
        const QByteArray watermark = "1\n00:00:00,000 --> 09:59:59,000\nw\n\n"
                                     "2\n00:20:00,000 --> 00:20:02,000\nb\n";
        QCOMPARE(check_subtitle(watermark, "a.srt", 1440).problem, Problem::none);
        QVERIFY(check_subtitle(kSrt, "a.srt", 1440).covers_little);
        QVERIFY(!check_subtitle(kSrt, "a.srt", 3).covers_little);
    }

    void shift_jis_is_converted_only_without_a_doubt() {
        const auto checked = check_subtitle(kShiftJis, "a.srt", 0);
        QCOMPARE(checked.problem, Problem::none);
        QCOMPARE(checked.bytes, kSrt);
        const QByteArray time = "1\n00:00:01,000 --> 00:00:02,000\n";
        // The same words in EUC-JP, which reads as half-width kana.
        QCOMPARE(
            check_subtitle(time + QByteArray::fromHex("c0b1a4acb8aba4a8a4eb"), "a.srt", 0).problem,
            Problem::unknown_encoding);
        QCOMPARE(check_subtitle(time + QByteArray::fromHex("90af82ff82"), "a.srt", 0).problem,
                 Problem::unknown_encoding);
        // Valid text that itself holds the character for a broken one.
        const QByteArray broken = time + "a\xEF\xBF\xBD\n";
        QCOMPARE(check_subtitle(broken, "a.srt", 0).bytes, broken);
        const auto utf16 = check_subtitle(
            QByteArray::fromHex("fffe") +
                [] {
                    const QString text = QString::fromUtf8(kSrt);
                    return QByteArray(reinterpret_cast<const char*>(text.utf16()), text.size() * 2);
                }(),
            "a.srt", 0);
        QCOMPARE(utf16.bytes, kSrt);
    }

    void a_subtitle_goes_beside_its_video() {
        const Fixture fixture;
        const auto installed = fixture.install(kSrt);
        QCOMPARE(installed.problem, Problem::none);
        QVERIFY(installed.beside_video);
        QCOMPARE(installed.path, fixture.folder + "/Show - 05.ja.srt");
        QCOMPARE(read_file(installed.path), kSrt);
        QCOMPARE(fixture.files(), QStringList{"Show - 05.ja.srt"});
        QVERIFY(QFileInfo(installed.path).permission(QFile::ReadGroup));
    }

    void an_existing_file_is_never_replaced() {
        const Fixture fixture;
        const QString own = fixture.folder + "/Show - 05.ja.srt";
        QVERIFY(write_file(own, kOther));
        const auto installed = fixture.install(kSrt);
        QCOMPARE(installed.path, fixture.folder + "/Show - 05.ja.2.srt");
        QCOMPARE(read_file(own), kOther);
        QCOMPARE(read_file(installed.path), kSrt);
        // The same download again adds no copy.
        QCOMPARE(fixture.install(kSrt).path, installed.path);
        QCOMPARE(fixture.install(kOther).path, own);
        QCOMPARE(fixture.files().size(), 2);
        // A link that leads nowhere is a name in use too.
        QVERIFY(QFile::link("/nowhere/target", fixture.folder + "/Show - 05.ja.ass"));
        const QByteArray ass = "[Events]\nDialogue: 0,0:00:01.00,0:00:02.00,,,0,0,0,,星\n";
        // The number is new among all formats, so it tells which came last.
        QCOMPARE(fixture.install(ass, "x.ass").path, fixture.folder + "/Show - 05.ja.3.ass");
    }

    void a_remote_name_never_forms_a_path() {
        const Fixture fixture;
        for (const auto* name :
             {"../../evil.srt", "/etc/evil.srt", "..\\evil.srt", "a.srt/../../b.srt", "\n.srt"}) {
            QCOMPARE(fixture.install(kSrt, name).path, fixture.folder + "/Show - 05.ja.srt");
        }
        QCOMPARE(QDir(fixture.dir.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot),
                 QStringList{"Show"});
    }

    void a_folder_that_takes_no_file_leaves_the_data_root() {
        const Fixture fixture;
        fixture.set_writable(false);
        if (QFileInfo(fixture.folder).isWritable()) {
            QSKIP("this user may write everywhere");
        }
        const auto installed = fixture.install(kSrt);
        QCOMPARE(installed.problem, Problem::none);
        QVERIFY(!installed.beside_video);
        QVERIFY(installed.path.startsWith(QString::fromStdString(fixture.data.string()) +
                                          "/video_subtitles/"));
        QCOMPARE(read_file(installed.path), kSrt);
        QVERIFY(fixture.files().isEmpty());
        QCOMPARE(
            install_subtitle(check_subtitle(kSrt, "a.srt", 0), fixture.video, kJa, {fixture.folder})
                .problem,
            Problem::not_saved);
    }

    // 85 kana are 255 bytes, so no suffix fits beside the video.
    void a_name_too_long_for_the_folder_still_saves() {
        Fixture fixture;
        fixture.video = fixture.folder + u'/' + QString(83, u'あ') + ".mkv";
        const auto installed = fixture.install(kSrt);
        QCOMPARE(installed.problem, Problem::none);
        QVERIFY(!installed.beside_video);
        QCOMPARE(read_file(installed.path), kSrt);
        QVERIFY(fixture.files().isEmpty());
    }
};

QTEST_GUILESS_MAIN(SubtitleFilesTest)
#include "tst_subtitle_files.moc"
