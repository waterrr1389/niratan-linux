// SPDX-License-Identifier: GPL-3.0-or-later
//
// Planning a season's subtitles, and saving them for several videos.

#include "services/player/playback_history.h"
#include "services/subtitles/download_run.h"
#include "services/subtitles/existing_subtitle.h"
#include "services/subtitles/season_plan.h"
#include "../support/file_io.h"
#include "../viewmodels/data_root.h"

#include <QDir>
#include <QFileInfo>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>

#include "services/storage/app_roots.h"

using namespace niratan::subtitles;
using niratan::player::PlaybackHistory;
using niratan::player::SubtitleSelection;
using niratan::test::read_file;
using niratan::test::TempDataRoot;
using niratan::test::write_file;
using State = JobResult::State;
using Why = PlannedFile::Why;

namespace {

const auto kJa = QStringLiteral("ja");
const QByteArray kSrt = "1\n00:00:01,000 --> 00:00:02,000\n星\n";

QList<Wanted> episodes(std::initializer_list<int> numbers, std::optional<int> season = {}) {
    QList<Wanted> videos;
    for (const int number : numbers) {
        Wanted wanted = wanted_for("/v/Show.mkv", kJa);
        wanted.episode = number;
        wanted.season = season;
        wanted.entry_fits = true;
        videos.append(wanted);
    }
    return videos;
}

QList<SeasonFile> files(const QStringList& names, const QString& pack = {}) {
    QList<SeasonFile> result;
    for (const auto& name : names) {
        result.append(season_file(name, pack));
    }
    return result;
}

SeasonPlan plan(const QList<Wanted>& videos, const QList<SeasonFile>& all,
                const std::optional<QString>& release = {},
                const QHash<int, QList<qsizetype>>& told = {}) {
    return plan_season(videos, all, told, kJa, release);
}

// The names chosen, with "" for none.
QStringList chosen(const SeasonPlan& plan, const QList<SeasonFile>& all) {
    QStringList names;
    for (const auto& video : plan.videos) {
        names.append(video.file ? all.at(*video.file).name : QString());
    }
    return names;
}

struct Fixture {
    TempDataRoot data;
    QString folder = data.path() + "/Show";
    PlaybackHistory history = PlaybackHistory::at_data_root();

    Fixture() { QDir().mkpath(folder); }

    QString video(int episode) const {
        const QString path = folder + QStringLiteral("/Show - %1.mkv").arg(episode);
        write_file(path, "video");
        return path;
    }

    static DownloadJob job(const QString& video, const Fetched& fetched) {
        return {.video = video,
                .duration = 0,
                .name = "../x.srt",
                .fetch = [fetched](QObject* context, auto done) {
                    QTimer::singleShot(0, context, [fetched, done] { done(fetched); });
                }};
    }

    static std::unique_ptr<DownloadRun> run(QList<DownloadJob> jobs, bool remember = true) {
        return std::make_unique<DownloadRun>(std::move(jobs), kJa, niratan::storage::data_root(),
                                             remember);
    }

    QStringList subtitles() const { return QDir(folder).entryList({"*.srt", ".*"}, QDir::Files); }
};

QList<State> states(const DownloadRun& run) {
    QList<State> result;
    for (const auto& job : run.results()) {
        result.append(job.state);
    }
    return result;
}

}  // namespace

class SeasonSubtitlesTest : public QObject {
    Q_OBJECT

   private slots:
    void a_season_keeps_to_one_release() {
        // "A" sorts first but has only one episode.
        const auto all = files({"[A] Show - 01.ja.srt", "[B] Show - 01.ja.srt",
                                "[B] Show - 02.ja.srt", "[B] Show - 03.ja.srt"});
        const auto result = plan(episodes({1, 2, 3}), all);
        QCOMPARE(result.releases, (QStringList{"b", "a"}));
        QCOMPARE(result.release, "b");
        QCOMPARE(chosen(result, all), (QStringList{all[1].name, all[2].name, all[3].name}));
        for (const auto& video : result.videos) {
            QVERIFY(video.certain && !video.other_release);
        }
    }

    void a_gap_is_filled_from_the_next_release() {
        const auto all = files({"[A] Show - 01.ja.srt", "[A] Show - 02.ja.srt",
                                "[B] Show - 03.ja.srt", "[B] Show - 01.ja.srt"});
        const auto result = plan(episodes({1, 2, 3, 4}), all, "b");
        QCOMPARE(result.release, "b");
        QCOMPARE(chosen(result, all),
                 (QStringList{all[3].name, all[1].name, all[2].name, QString()}));
        QCOMPARE(result.videos[1].other_release, true);
        QCOMPARE(result.videos[0].other_release, false);
        QCOMPARE(result.videos[3], PlannedFile());
    }

    void only_certain_files_are_ticked() {
        const auto all = files({"Show - 01.srt", "Show - 02.en.srt", "Show - 03 [CHS_JP].ass",
                                "Show - 04-05.ja.srt", "Show.S01E06.ja.srt"});
        const auto result = plan(episodes({1, 2, 3, 4, 6}, 2), all);
        QCOMPARE(chosen(result, all),
                 (QStringList{all[0].name, QString(), all[2].name, QString(), QString()}));
        QCOMPARE(result.videos[1].why, Why::other_language);
        for (const auto& video : result.videos) {
            QVERIFY(!video.certain);
        }
        QCOMPARE(plan({Wanted()}, all).videos[0].why, Why::no_episode);
    }

    void a_marked_file_beats_an_unmarked_one_unless_its_release_is_chosen() {
        const auto all = files({"[A] Show - 01.srt", "[A] Show - 02.srt", "[B] Show - 01.ja.srt"});
        QCOMPARE(chosen(plan(episodes({1, 2}), all), all), (QStringList{all[2].name, all[1].name}));
        const auto result = plan(episodes({1, 2}), all, "a");
        QCOMPARE(chosen(result, all), (QStringList{all[0].name, all[1].name}));
        QVERIFY(!result.videos[0].certain);
    }

    void no_file_goes_to_two_episodes() {
        // Numbered on from the season before; the site knows two of them.
        const auto all = files({"Show - 13.ja.srt", "Show - 14.ja.srt"});
        QCOMPARE(chosen(plan(episodes({1, 2, 3}), all), all), (QStringList{"", "", ""}));
        const auto result = plan(episodes({1, 2, 3, 13}), all, {}, {{1, {0}}, {2, {1}}, {3, {1}}});
        // 13 has the first by its name, so the site's word for 1 gives way.
        QCOMPARE(chosen(result, all), (QStringList{"", all[1].name, "", all[0].name}));
        QVERIFY(result.videos[1].told && !result.videos[1].certain);
        QVERIFY(result.videos[3].certain);
    }

    void two_videos_of_one_episode_are_left_to_the_user() {
        const auto all = files({"Show - 01.ja.srt", "Show - 02.ja.srt"});
        const auto result = plan(episodes({1, 1, 2}), all);
        QVERIFY(result.videos[0].shared && !result.videos[0].certain);
        QVERIFY(result.videos[1].shared && !result.videos[1].certain);
        QVERIFY(result.videos[2].certain);
    }

    void extras_and_other_seasons_never_go_to_an_episode() {
        const auto all = files({"Show OVA 01.ja.srt", "Show - 02.5.ja.srt", "Show.S02E03.ja.srt",
                                "Show.S00E04.ja.srt", "Show - 05v2.ja.srt"});
        const auto result =
            plan(episodes({1, 2, 3, 4, 5}), all, {}, {{1, {0}}, {2, {1}}, {3, {2}}});
        QCOMPARE(chosen(result, all), (QStringList{"", "", "", "", all[4].name}));
        QVERIFY(result.videos[4].certain);
        auto ova = episodes({1});
        ova[0].extra = "ova";
        QCOMPARE(chosen(plan(ova, all), all), QStringList{all[0].name});
    }

    void numbers_that_may_run_on_are_not_certain() {
        const auto all = files({"Show - 13.ja.srt", "Show - 14.ja.srt"});
        QVERIFY(!plan(episodes({13}, 2), all).videos[0].certain);
        QVERIFY(plan(episodes({13}), all).videos[0].certain);
        QVERIFY(plan(episodes({13}, 2), files({"Show S2 - 13.ja.srt"})).videos[0].certain);
    }

    void folders_of_a_pack_need_a_stated_season() {
        const auto seasons = files({"Season 1/01.ja.srt", "Season 2/01.ja.srt"}, "Show.zip");
        const auto second = plan(episodes({1}, 2), seasons);
        QCOMPARE(chosen(second, seasons), QStringList{"Season 2/01.ja.srt"});
        QVERIFY(second.videos[0].certain);
        const auto groups = files({"A/01.ja.srt", "B/01.ja.srt"}, "Show.zip");
        QVERIFY(!plan(episodes({1}, 1), groups).videos[0].certain);
    }

    void the_files_of_a_pack_are_one_release() {
        const auto all =
            files({"01.ja.srt", "02.ja.srt"}, "Show (01-02).zip") + files({"[A] Show - 01.ja.srt"});
        const auto result = plan(episodes({1, 2}), all);
        QCOMPARE(result.releases, (QStringList{"Show (01-02).zip", "a"}));
        QCOMPARE(chosen(result, all), (QStringList{"01.ja.srt", "02.ja.srt"}));
    }

    void a_subtitle_the_video_has_is_found() {
        const Fixture fixture;
        const QString video = fixture.video(1);
        const auto found = [&] {
            SidecarFolders listed;
            return existing_subtitle(
                video, kJa, subtitle_folders(video, niratan::storage::data_root()), listed);
        };
        QCOMPARE(found(), QString());
        QVERIFY(write_file(fixture.folder + "/Show - 1.en.srt", kSrt));
        QVERIFY(write_file(fixture.folder + "/Show - 11.ja.srt", kSrt));
        QVERIFY(write_file(fixture.folder + "/Show - 1.ja.forced.srt", kSrt));
        QVERIFY(write_file(fixture.folder + "/Show - 1 b.mkv", "video"));
        QVERIFY(write_file(fixture.folder + "/Show - 1 b.ja.srt", kSrt));
        QVERIFY(write_file(fixture.folder + "/Show - 1.srt", "1\n00:00:01 --> 00:00:02\nstar\n"));
        QCOMPARE(found(), QString());
        QVERIFY(write_file(fixture.folder + "/Show - 1.srt", "ほし"));
        QCOMPARE(found(), "Show - 1.srt");
        QVERIFY(write_file(fixture.folder + "/Show - 1.ja.2.ass", kSrt));
        QCOMPARE(found(), "Show - 1.ja.2.ass");
    }

    void an_unmarked_subtitle_may_be_english() {
        const Fixture fixture;
        const QString video = fixture.video(1);
        const auto found = [&](const QByteArray& line) {
            write_file(fixture.folder + "/Show - 1.srt", "1\n00:00:01 --> 00:00:02\n" + line);
            SidecarFolders listed;
            return existing_subtitle(video, "en", {fixture.folder}, listed);
        };
        QCOMPARE(found("What did you do with the caf\xe9, and why?"), "Show - 1.srt");
        QCOMPARE(found("Que faites-vous l\xe0 ?"), QString());
        QCOMPARE(found("星"), QString());
    }

    void one_failure_does_not_stop_the_rest() {
        const Fixture fixture;
        const auto run = Fixture::run({Fixture::job(fixture.video(1), {kSrt, {}}),
                                       Fixture::job(fixture.video(2), {{}, "gone"}),
                                       Fixture::job(fixture.video(3), {"<html>", {}}),
                                       Fixture::job(fixture.folder + "/none.mkv", {kSrt, {}}),
                                       Fixture::job(fixture.video(5), {kSrt, {}})});
        const QSignalSpy finished(run.get(), &DownloadRun::finished);
        run->start();
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(states(*run),
                 (QList<State>{State::saved, State::failed, State::failed, State::failed,
                               State::saved}));
        QCOMPARE(run->results()[1].error, "gone");
        QCOMPARE(run->results()[2].problem, Problem::not_a_subtitle);
        QCOMPARE(run->results()[3].problem, Problem::no_video);
        QCOMPARE(fixture.subtitles(), (QStringList{"Show - 1.ja.srt", "Show - 5.ja.srt"}));
        QVERIFY(!run->running());
    }

    // The player saves its own state between the downloads, as it does while
    // one of the videos is open.
    void only_the_saved_videos_choice_is_replaced() {
        const Fixture fixture;
        const QStringList videos{fixture.video(1), fixture.video(2), fixture.video(3)};
        niratan::player::SubtitleTrackIdentity track;
        track.id = 3;
        track.title = "t";
        for (const auto& video : videos) {
            PlaybackHistory history = fixture.history;
            QVERIFY(history.save(video, 60, 1440));
            QVERIFY(history.save_subtitle_selection(video, track));
            QVERIFY(history.save_secondary_subtitle_selection(video, QString("/other.srt")));
        }
        const auto run = Fixture::run(
            {Fixture::job(videos[0], {kSrt, {}}), Fixture::job(videos[1], {{}, "gone"})});
        PlaybackHistory player = PlaybackHistory::at_data_root();
        connect(run.get(), &DownloadRun::jobChanged, this, [&player, &videos] {
            player.save(videos[0], player.state(videos[0])->position + 1, 1440);
        });
        const QSignalSpy finished(run.get(), &DownloadRun::finished);
        run->start();
        QTRY_COMPARE(finished.size(), 1);

        const auto history = PlaybackHistory::at_data_root();
        const auto choice = [&](int video) { return history.subtitle_selection(videos[video]); };
        QCOMPARE(choice(0), SubtitleSelection(fixture.folder + "/Show - 1.ja.srt"));
        QCOMPARE(choice(1), SubtitleSelection(track));
        QCOMPARE(choice(2), SubtitleSelection(track));
        for (const auto& video : videos) {
            QCOMPARE(history.secondary_subtitle_selection(video),
                     SubtitleSelection(QString("/other.srt")));
            QCOMPARE(history.state(video)->duration, 1440);
        }
        QVERIFY(history.state(videos[0])->position > 60);
        QCOMPARE(history.state(videos[2])->position, 60);
    }

    void no_choice_is_remembered_when_none_are() {
        const Fixture fixture;
        const QString video = fixture.video(1);
        const auto run = Fixture::run({Fixture::job(video, {kSrt, {}})}, false);
        const QSignalSpy finished(run.get(), &DownloadRun::finished);
        run->start();
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(fixture.subtitles().size(), 1);
        QCOMPARE(PlaybackHistory::at_data_root().subtitle_selection(video), std::nullopt);
    }

    void cancel_keeps_what_is_saved() {
        const Fixture fixture;
        auto held = Fixture::job(fixture.video(2), {kSrt, {}});
        std::function<void(const Fetched&)> late;
        QPointer<QObject> request;
        held.fetch = [&](QObject* context, auto done) {
            request = context;
            late = done;
        };
        const auto run = Fixture::run({Fixture::job(fixture.video(1), {kSrt, {}}), held,
                                       Fixture::job(fixture.video(3), {kSrt, {}})});
        const QSignalSpy finished(run.get(), &DownloadRun::finished);
        run->start();
        QTRY_VERIFY(request);
        run->cancel();
        QVERIFY(!request);
        QCOMPARE(finished.size(), 1);
        QCOMPARE(states(*run), (QList<State>{State::saved, State::canceled, State::canceled}));
        QTest::qWait(20);
        QCOMPARE(fixture.subtitles(), QStringList{"Show - 1.ja.srt"});
        run->cancel();
        QCOMPARE(finished.size(), 1);
    }
};

QTEST_GUILESS_MAIN(SeasonSubtitlesTest)
#include "tst_season_subtitles.moc"
