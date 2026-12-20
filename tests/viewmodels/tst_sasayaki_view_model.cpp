// SPDX-License-Identifier: GPL-3.0-or-later
//
// The pure Sasayaki player policy.

#include "viewmodels/sasayaki/sasayaki_player_policy.h"

#include <QTest>

#include <cstddef>
#include <limits>
#include <optional>
#include <vector>

using niratan::sasayaki::SasayakiMatch;
using niratan::viewmodels::cue_follow_decision;
using niratan::viewmodels::cue_index_at_offset;
using niratan::viewmodels::CueFollowAction;
using niratan::viewmodels::CueFollowDecision;
using niratan::viewmodels::flush_position;
using niratan::viewmodels::persisted_second;
using niratan::viewmodels::restore_cue_decision;
using niratan::viewmodels::RestoreCueDecision;
using niratan::viewmodels::tick_lands;

namespace {

void expect_position(const std::optional<double>& actual, std::optional<double> expected) {
    if (!expected.has_value()) {
        QVERIFY(!actual.has_value());
        return;
    }
    QVERIFY(actual.has_value());
    QCOMPARE(*actual, *expected);
}

}  // namespace

class SasayakiViewModelTest : public QObject {
    Q_OBJECT

   private slots:
    void tickLands();
    void persistedSecond_data();
    void persistedSecond();
    void flushPosition();
    void restoreCueDecision();
    void cueFollowDecision();
    void cueIndexAtOffset();
};

// A tick within 0.75 s of the pending target lands, a farther one is
// ignored.
void SasayakiViewModelTest::tickLands() {
    QVERIFY(tick_lands(3.0, std::nullopt));
    QVERIFY(tick_lands(10.0, 10.0));
    QVERIFY(tick_lands(10.75, 10.0));
    QVERIFY(tick_lands(9.25, 10.0));
    QVERIFY(!tick_lands(10.750001, 10.0));
    QVERIFY(!tick_lands(9.249999, 10.0));
}

// The tick persists the raw seconds once per whole second.
void SasayakiViewModelTest::persistedSecond_data() {
    QTest::addColumn<double>("seconds");
    QTest::addColumn<int>("last_second");
    QTest::addColumn<bool>("writes");
    QTest::addColumn<double>("expected");

    QTest::newRow("first second") << 0.0 << -1 << true << 0.0;
    QTest::newRow("same whole second") << 0.999 << 0 << false << 0.0;
    QTest::newRow("whole second") << 1.0 << 0 << true << 1.0;
    QTest::newRow("raw seconds are written") << 1.99 << 0 << true << 1.99;
    QTest::newRow("floor keeps the second") << 2.999 << 2 << false << 0.0;
    QTest::newRow("floor crosses at the second") << 3.0 << 2 << true << 3.0;
    QTest::newRow("delay crossing") << 4.2 << 4 << false << 0.0;
}

void SasayakiViewModelTest::persistedSecond() {
    QFETCH(double, seconds);
    QFETCH(int, last_second);
    QFETCH(bool, writes);
    QFETCH(double, expected);

    const std::optional<double> written = persisted_second(seconds, last_second);
    QCOMPARE(written.has_value(), writes);
    if (writes && written.has_value()) {
        QCOMPARE(*written, expected);
    }
}

// A pending target is written as-is first; a paused player writes
// nothing; a playing player samples its position when finite.
void SasayakiViewModelTest::flushPosition() {
    expect_position(flush_position(7.5, true, 3.0, 2.0), 7.5);
    expect_position(flush_position(7.5, false, std::nullopt, 2.0), 7.5);
    expect_position(flush_position(std::nullopt, false, 4.0, 3.0), std::nullopt);
    expect_position(flush_position(std::nullopt, true, 4.25, 3.0), 4.25);
    expect_position(flush_position(std::nullopt, true, std::nullopt, 3.5), 3.5);
    expect_position(
        flush_position(std::nullopt, true, std::numeric_limits<double>::quiet_NaN(), 3.5), 3.5);
    expect_position(
        flush_position(std::nullopt, true, std::numeric_limits<double>::infinity(), 3.5), 3.5);
}

// A completed restore picks the pending cue of the restored chapter, else the
// timeline cue of that chapter, and leaves every flag untouched without match
// data.
void SasayakiViewModelTest::restoreCueDecision() {
    const std::optional<std::string> pending{"p"};
    const std::optional<std::string> timeline{"t"};

    // Without match data nothing is handled and no flag changes.
    QCOMPARE(restore_cue_decision(false, true, pending, 0, true, true, true, 0, timeline, 0),
             (RestoreCueDecision{false, std::nullopt, false, false}));
    // A pending cue of the restored chapter wins; the reveal flag and a resume
    // with auto-scroll each request a reveal.
    QCOMPARE(restore_cue_decision(true, true, pending, 0, true, false, false, 0, std::nullopt, 0),
             (RestoreCueDecision{true, pending, true, false}));
    QCOMPARE(restore_cue_decision(true, true, pending, 0, false, true, true, 0, std::nullopt, 0),
             (RestoreCueDecision{true, pending, true, true}));
    QCOMPARE(restore_cue_decision(true, true, pending, 0, false, true, false, 0, std::nullopt, 0),
             (RestoreCueDecision{true, pending, false, true}));
    // A pending cue of another chapter falls back to the timeline cue of the
    // restored chapter, else to no cue.
    QCOMPARE(restore_cue_decision(true, true, pending, 1, false, true, true, 0, timeline, 0),
             (RestoreCueDecision{true, timeline, true, true}));
    QCOMPARE(restore_cue_decision(true, true, pending, 1, false, true, true, 0, std::nullopt, 0),
             (RestoreCueDecision{true, std::nullopt, false, true}));
    // Without a transition the timeline cue still displays when it belongs to
    // the restored chapter, and reveals only with a resume and auto-scroll.
    QCOMPARE(restore_cue_decision(true, false, std::nullopt, 0, false, false, true, 0, timeline, 0),
             (RestoreCueDecision{true, timeline, false, false}));
    QCOMPARE(restore_cue_decision(true, false, std::nullopt, 0, false, false, true, 0, timeline, 1),
             (RestoreCueDecision{true, std::nullopt, false, false}));
    QCOMPARE(
        restore_cue_decision(true, false, std::nullopt, 0, false, false, true, 0, std::nullopt, 0),
        (RestoreCueDecision{true, std::nullopt, false, false}));
}

// A cue update clears without a cue, ignores the displayed cue, displays one in
// the open chapter and follows another chapter only with auto-scroll and a first
// start.
void SasayakiViewModelTest::cueFollowDecision() {
    const auto decision = [](CueFollowAction action, bool reveal) {
        return CueFollowDecision{action, reveal};
    };

    QCOMPARE(cue_follow_decision(false, true, false, "a", 0, "", 0, true, true),
             decision(CueFollowAction::none, false));
    QCOMPARE(cue_follow_decision(true, false, false, "a", 0, "", 0, true, true),
             decision(CueFollowAction::none, false));
    QCOMPARE(cue_follow_decision(true, true, true, "a", 0, "", 0, true, true),
             decision(CueFollowAction::none, false));

    QCOMPARE(cue_follow_decision(true, true, false, "", 0, "", 0, true, true),
             decision(CueFollowAction::clear, false));
    QCOMPARE(cue_follow_decision(true, true, false, "a", 0, "a", 0, true, true),
             decision(CueFollowAction::none, false));
    QCOMPARE(cue_follow_decision(true, true, false, "a", 0, "", 0, false, false),
             decision(CueFollowAction::display, false));
    QCOMPARE(cue_follow_decision(true, true, false, "a", 0, "b", 0, true, true),
             decision(CueFollowAction::display, true));

    QCOMPARE(cue_follow_decision(true, true, false, "b", 1, "a", 0, true, true),
             decision(CueFollowAction::follow, false));
    QCOMPARE(cue_follow_decision(true, true, false, "b", 1, "a", 0, false, true),
             decision(CueFollowAction::clear, false));
    QCOMPARE(cue_follow_decision(true, true, false, "b", 1, "a", 0, true, false),
             decision(CueFollowAction::clear, false));
}

// Finding a cue picks the first match of the chapter whose stored range contains
// the offset; a range end, a gap and another chapter find nothing.
void SasayakiViewModelTest::cueIndexAtOffset() {
    const auto match = [](int chapter, int start, int length) {
        SasayakiMatch value;
        value.chapter_index = chapter;
        value.start = start;
        value.length = length;
        return value;
    };
    const std::vector<SasayakiMatch> matches{match(0, 10, 5), match(0, 20, 5), match(1, 0, 4),
                                             match(1, 10, 2)};
    const std::optional<std::size_t> a{std::size_t{0}};
    const std::optional<std::size_t> b{std::size_t{1}};
    const std::optional<std::size_t> c{std::size_t{2}};
    const std::optional<std::size_t> d{std::size_t{3}};

    struct Case {
        int chapter;
        int offset;
        std::optional<std::size_t> expected;
    };
    const Case cases[] = {
        {0, 10, a},
        {0, 12, a},
        {0, 14, a},
        {0, 15, std::nullopt},
        {0, 20, b},
        {0, 5, std::nullopt},
        {0, 25, std::nullopt},
        {0, -1, std::nullopt},
        {1, 0, c},
        {1, 2, c},
        {1, 4, std::nullopt},
        {1, 10, d},
        {1, 11, d},
        {1, 12, std::nullopt},
        {2, 0, std::nullopt},
    };
    for (const Case& item : cases) {
        QVERIFY2(
            cue_index_at_offset(matches, item.chapter, item.offset) == item.expected,
            qPrintable(QStringLiteral("chapter %1 offset %2").arg(item.chapter).arg(item.offset)));
    }

    QVERIFY(!cue_index_at_offset({}, 0, 0).has_value());
}

QTEST_APPLESS_MAIN(SasayakiViewModelTest)
#include "tst_sasayaki_view_model.moc"
