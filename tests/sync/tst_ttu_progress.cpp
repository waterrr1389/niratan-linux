// SPDX-License-Identifier: GPL-3.0-or-later
// The ttu progress decision of services/sync/ttu_progress.h: resolve_progress,
// bookmark_milliseconds and push_timestamp. Swift's ttu sync has no conflict
// rule (SyncManager.determineSyncDirection lets the newer date win); the
// table here is the owner's decision recorded in the header, and the
// no-baseline rows keep determineSyncDirection's answers.

#include "services/sync/ttu_progress.h"

#include <QTest>

#include <format>

using namespace niratan;
using sync::DriveFile;
using sync::ProgressAction;
using sync::TtuBaseline;

Q_DECLARE_METATYPE(ProgressAction)

namespace {

constexpr double unix_reference = 978307200.0;
constexpr qint64 base_ms = 1690000000000;

books::Bookmark local_at(std::int64_t ms, int characters = 300) {
    return {1, 0.125, characters, ms / 1000.0 - unix_reference};
}

DriveFile remote_at(std::int64_t ms) {
    return {"p", std::format("progress_1_6_{}_0.25.json", ms), {}, {}};
}

}  // namespace

class TtuProgressTest : public QObject {
    Q_OBJECT

   private slots:
    void bookmark_milliseconds_truncates_the_export_stamp() {
        QCOMPARE(sync::bookmark_milliseconds(local_at(base_ms + 2000)),
                 std::optional<std::int64_t>{std::int64_t{base_ms + 2000}});
        QCOMPARE(sync::bookmark_milliseconds({1, 0.5, 10, 711692802.5}),
                 std::optional<std::int64_t>{1690000002500});
        QCOMPARE(sync::bookmark_milliseconds({1, 0.5, 10, std::nullopt}), std::nullopt);
    }

    // Without a baseline the newer date wins, as determineSyncDirection.
    void no_baseline_lets_the_newer_date_win_data() {
        QTest::addColumn<qint64>("local");
        QTest::addColumn<qint64>("remote");
        QTest::addColumn<ProgressAction>("expected");
        QTest::newRow("local newer") << base_ms + 5 << base_ms << ProgressAction::push;
        QTest::newRow("remote newer") << base_ms << base_ms + 5 << ProgressAction::pull;
        QTest::newRow("equal") << base_ms << base_ms << ProgressAction::synced;
    }

    void no_baseline_lets_the_newer_date_win() {
        QFETCH(qint64, local);
        QFETCH(qint64, remote);
        QFETCH(ProgressAction, expected);
        QCOMPARE(sync::resolve_progress(local_at(local), remote_at(remote), std::nullopt, 300),
                 expected);
        // A different remote position changes nothing without a baseline.
        QCOMPARE(sync::resolve_progress(local_at(local), remote_at(remote), std::nullopt, 900),
                 expected);
    }

    // A missing side always loses, with or without a baseline.
    void missing_sides_lose_data() {
        QTest::addColumn<bool>("with_baseline");
        QTest::newRow("no baseline") << false;
        QTest::newRow("baseline") << true;
    }

    void missing_sides_lose() {
        QFETCH(bool, with_baseline);
        const auto base =
            with_baseline ? std::optional{TtuBaseline{base_ms, base_ms}} : std::nullopt;
        const books::Bookmark undated{1, 0.125, 300, std::nullopt};
        QCOMPARE(sync::resolve_progress(std::nullopt, remote_at(base_ms + 9), base, std::nullopt),
                 ProgressAction::pull);
        QCOMPARE(sync::resolve_progress(undated, remote_at(base_ms + 9), base, std::nullopt),
                 ProgressAction::pull);
        QCOMPARE(sync::resolve_progress(local_at(base_ms + 9), std::nullopt, base, std::nullopt),
                 ProgressAction::push);
        QCOMPARE(sync::resolve_progress(std::nullopt, std::nullopt, base, std::nullopt),
                 ProgressAction::synced);
        // A progress file whose name carries no date counts as no remote date.
        const DriveFile unnamed{"p", "progress_fixture", {}, {}};
        QCOMPARE(sync::resolve_progress(local_at(base_ms + 9), unnamed, base, std::nullopt),
                 ProgressAction::push);
    }

    void one_sided_moves_sync_silently_data() {
        QTest::addColumn<qint64>("local");
        QTest::addColumn<qint64>("remote");
        QTest::addColumn<ProgressAction>("expected");
        QTest::newRow("neither moved") << base_ms << base_ms << ProgressAction::synced;
        // An exported stamp read back through reference seconds may lose 1 ms.
        QTest::newRow("local 1 ms below") << base_ms - 1 << base_ms << ProgressAction::synced;
        QTest::newRow("local 1 ms above") << base_ms + 1 << base_ms << ProgressAction::synced;
        QTest::newRow("only local moved") << base_ms + 2000 << base_ms << ProgressAction::push;
        QTest::newRow("local moved 2 ms") << base_ms + 2 << base_ms << ProgressAction::push;
        QTest::newRow("only remote moved") << base_ms << base_ms + 2000 << ProgressAction::pull;
        QTest::newRow("remote moved 1 ms") << base_ms << base_ms + 1 << ProgressAction::pull;
        // Moved means changed, not newer: a remote rewritten with an older
        // date still moved, and an untouched local older than it still loses.
        QTest::newRow("remote moved older") << base_ms << base_ms - 2000 << ProgressAction::pull;
        QTest::newRow("local moved older") << base_ms - 2000 << base_ms << ProgressAction::push;
    }

    void one_sided_moves_sync_silently() {
        QFETCH(qint64, local);
        QFETCH(qint64, remote);
        QFETCH(ProgressAction, expected);
        const TtuBaseline base{base_ms, base_ms};
        QCOMPARE(sync::resolve_progress(local_at(local), remote_at(remote), base, std::nullopt),
                 expected);
        QCOMPARE(sync::resolve_progress(local_at(local), remote_at(remote), base, 900), expected);
    }

    // The baseline halves are compared separately: after a synced result
    // whose dates differ, neither side counts as moved.
    void baseline_halves_are_independent() {
        const TtuBaseline base{base_ms + 7000, base_ms};
        QCOMPARE(sync::resolve_progress(local_at(base_ms + 7000), remote_at(base_ms), base,
                                        std::nullopt),
                 ProgressAction::synced);
        QCOMPARE(sync::resolve_progress(local_at(base_ms + 9000), remote_at(base_ms), base,
                                        std::nullopt),
                 ProgressAction::push);
        QCOMPARE(sync::resolve_progress(local_at(base_ms + 7000), remote_at(base_ms + 1), base,
                                        std::nullopt),
                 ProgressAction::pull);
    }

    void both_moved_data() {
        QTest::addColumn<int>("local_characters");
        QTest::addColumn<int>("remote_characters");
        QTest::addColumn<bool>("remote_known");
        QTest::addColumn<ProgressAction>("expected");
        QTest::newRow("same characters") << 600 << 600 << true << ProgressAction::synced;
        QTest::newRow("one below") << 599 << 600 << true << ProgressAction::synced;
        QTest::newRow("one above") << 601 << 600 << true << ProgressAction::synced;
        QTest::newRow("two apart") << 602 << 600 << true << ProgressAction::conflict;
        QTest::newRow("far apart") << 360 << 700 << true << ProgressAction::conflict;
        QTest::newRow("remote unread") << 600 << 600 << false << ProgressAction::conflict;
    }

    // Both sides moved: the same position syncs silently, otherwise the user
    // decides, whichever date is newer.
    void both_moved() {
        QFETCH(int, local_characters);
        QFETCH(int, remote_characters);
        QFETCH(bool, remote_known);
        QFETCH(ProgressAction, expected);
        const TtuBaseline base{base_ms, base_ms};
        const auto remote = remote_known ? std::optional{remote_characters} : std::nullopt;
        QCOMPARE(sync::resolve_progress(local_at(base_ms + 9000, local_characters),
                                        remote_at(base_ms + 5000), base, remote),
                 expected);
        QCOMPARE(sync::resolve_progress(local_at(base_ms + 5000, local_characters),
                                        remote_at(base_ms + 9000), base, remote),
                 expected);
    }

    void push_timestamp_passes_the_remote() {
        QCOMPARE(sync::push_timestamp(base_ms + 2000, base_ms), base_ms + 2000);
        QCOMPARE(sync::push_timestamp(base_ms, base_ms), base_ms + 1);
        QCOMPARE(sync::push_timestamp(base_ms, base_ms + 5000), base_ms + 5001);
        QCOMPARE(sync::push_timestamp(base_ms, std::nullopt), base_ms);
    }
};

QTEST_APPLESS_MAIN(TtuProgressTest)
#include "tst_ttu_progress.moc"
