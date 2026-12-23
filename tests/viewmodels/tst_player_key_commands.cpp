// SPDX-License-Identifier: GPL-3.0-or-later
//
// Tests for viewmodels/player/player_key_commands.h: the player's key decisions
// and time formatting.

#include "viewmodels/player/player_key_commands.h"

#include <QMetaEnum>
#include <QTest>

#include <limits>

using niratan::viewmodels::PlayerKeyDecision;
using niratan::viewmodels::PlayerKeyPress;
using niratan::viewmodels::PlayerKeys;
using Command = PlayerKeys::Command;
using Acceptance = PlayerKeys::Acceptance;

Q_DECLARE_METATYPE(PlayerKeyPress)
Q_DECLARE_METATYPE(PlayerKeyDecision)

namespace niratan::viewmodels {

char* toString(const PlayerKeyDecision& decision) {
    const QMetaEnum commands = QMetaEnum::fromType<PlayerKeys::Command>();
    const QMetaEnum acceptances = QMetaEnum::fromType<PlayerKeys::Acceptance>();
    const char* command = commands.valueToKey(static_cast<int>(decision.command));
    const char* acceptance = acceptances.valueToKey(static_cast<int>(decision.acceptance));
    const QByteArray text = QByteArray(command ? command : "?") + "(" +
        QByteArray::number(decision.argument) + ") " + QByteArray(acceptance ? acceptance : "?");
    return qstrdup(text.constData());
}

}  // namespace niratan::viewmodels

namespace {

constexpr Qt::KeyboardModifiers plain = Qt::NoModifier;
constexpr Qt::KeyboardModifiers alt = Qt::AltModifier;
constexpr Qt::KeyboardModifiers shift = Qt::ShiftModifier;
constexpr Qt::KeyboardModifiers control = Qt::ControlModifier;
constexpr Qt::KeyboardModifiers meta = Qt::MetaModifier;
constexpr Qt::KeyboardModifiers keypad = Qt::KeypadModifier;

constexpr int seekInterval = 10;

// A loaded player with no text field focused and a windowed page.
PlayerKeyPress ready(int key, Qt::KeyboardModifiers modifiers, bool repeat = false) {
    PlayerKeyPress press;
    press.key = key;
    press.modifiers = modifiers;
    press.auto_repeat = repeat;
    press.full_screen = false;
    press.playback_ready = true;
    press.text_field_focused = false;
    press.seek_interval = seekInterval;
    return press;
}

PlayerKeyPress fullScreen(PlayerKeyPress press) {
    press.full_screen = true;
    return press;
}

PlayerKeyPress notReady(PlayerKeyPress press) {
    press.playback_ready = false;
    return press;
}

PlayerKeyPress textField(PlayerKeyPress press) {
    press.text_field_focused = true;
    return press;
}

PlayerKeyDecision run(Command command, double argument = 0) {
    return {command, argument, Acceptance::Always};
}

PlayerKeyDecision runWithResult(Command command) {
    return {command, 0, Acceptance::Result};
}

// Accepted, nothing runs: a repeat the page swallows.
PlayerKeyDecision swallowed() {
    return {Command::None, 0, Acceptance::Always};
}

// Not accepted, nothing runs.
PlayerKeyDecision ignored() {
    return {Command::None, 0, Acceptance::Never};
}

void addColumns() {
    QTest::addColumn<PlayerKeyPress>("press");
    QTest::addColumn<PlayerKeyDecision>("expected");
}

void row(const char* name, const PlayerKeyPress& press, const PlayerKeyDecision& expected) {
    QTest::newRow(name) << press << expected;
}

}  // namespace

class TestPlayerKeyCommands : public QObject {
    Q_OBJECT

   private:
    void comparePress() {
        QFETCH(PlayerKeyPress, press);
        QFETCH(PlayerKeyDecision, expected);
        QCOMPARE(niratan::viewmodels::decide_player_key_press(press), expected);
    }

   private slots:
    void escape_closes_the_topmost_thing();
    void notReadyOrTextField_data() {
        addColumns();
        row("not ready space", notReady(ready(Qt::Key_Space, plain)), ignored());
        row("not ready mine", notReady(ready(Qt::Key_Z, control | shift)), ignored());
        row("not ready left", notReady(ready(Qt::Key_Left, plain)), ignored());
        row("not ready left repeat", notReady(ready(Qt::Key_Left, plain, true)), ignored());
        row("not ready episode", notReady(ready(Qt::Key_Right, control | shift)), ignored());
        row("not ready subtitle delay", notReady(ready(Qt::Key_Comma, alt)), ignored());
        row("not ready full screen space", notReady(fullScreen(ready(Qt::Key_Space, plain))),
            ignored());
        row("text field space", textField(ready(Qt::Key_Space, plain)), ignored());
        row("text field mine", textField(ready(Qt::Key_Z, control | shift)), ignored());
        row("text field left", textField(ready(Qt::Key_Left, plain)), ignored());
        row("text field shift f", textField(ready(Qt::Key_F, shift)), ignored());
        row("text field m", textField(ready(Qt::Key_M, plain)), ignored());
    }
    void notReadyOrTextField() { comparePress(); }

    void mine_data() {
        addColumns();
        row("control shift z", ready(Qt::Key_Z, control | shift),
            run(Command::MineCurrentSubtitle));
        row("repeat", ready(Qt::Key_Z, control | shift, true), swallowed());
        row("keypad bit ignored", ready(Qt::Key_Z, control | shift | keypad),
            run(Command::MineCurrentSubtitle));
        row("with alt", ready(Qt::Key_Z, control | shift | alt), ignored());
        row("with alt repeat", ready(Qt::Key_Z, control | shift | alt, true), ignored());
        row("with meta", ready(Qt::Key_Z, control | shift | meta), ignored());
        row("control only", ready(Qt::Key_Z, control), ignored());
        row("shift only", ready(Qt::Key_Z, shift), ignored());
        row("plain", ready(Qt::Key_Z, plain), ignored());
    }
    void mine() { comparePress(); }

    void episodes_data() {
        addColumns();
        row("previous", ready(Qt::Key_Left, control | shift),
            runWithResult(Command::PlayPreviousEpisode));
        row("previous repeat", ready(Qt::Key_Left, control | shift, true), ignored());
        row("next", ready(Qt::Key_Right, control | shift), runWithResult(Command::PlayNextEpisode));
        row("next repeat", ready(Qt::Key_Right, control | shift, true), ignored());
        row("previous with alt", ready(Qt::Key_Left, control | shift | alt), ignored());
        row("next with meta", ready(Qt::Key_Right, control | shift | meta), ignored());
        row("previous control only", ready(Qt::Key_Left, control), ignored());
    }
    void episodes() { comparePress(); }

    void shiftToggles_data() {
        addColumns();
        row("shift f", ready(Qt::Key_F, shift), run(Command::ToggleSubtitleGapFastForward));
        row("shift f repeat", ready(Qt::Key_F, shift, true), ignored());
        row("shift v", ready(Qt::Key_V, shift), run(Command::ToggleSecondarySubtitles));
        row("shift v repeat", ready(Qt::Key_V, shift, true), ignored());
        row("alt shift f", ready(Qt::Key_F, alt | shift), ignored());
        row("alt shift v", ready(Qt::Key_V, alt | shift), ignored());
        row("alt f", ready(Qt::Key_F, alt), ignored());
        row("alt v", ready(Qt::Key_V, alt), ignored());
    }
    void shiftToggles() { comparePress(); }

    void subtitleCueSeek_data() {
        addColumns();
        row("alt left", ready(Qt::Key_Left, alt), runWithResult(Command::SeekPreviousSubtitleCue));
        row("alt left repeat", ready(Qt::Key_Left, alt, true), ignored());
        row("alt right", ready(Qt::Key_Right, alt), runWithResult(Command::SeekNextSubtitleCue));
        row("alt right repeat", ready(Qt::Key_Right, alt, true), ignored());
    }
    void subtitleCueSeek() { comparePress(); }

    void subtitleAlign_data() {
        addColumns();
        row("shift left", ready(Qt::Key_Left, shift),
            runWithResult(Command::AlignPreviousSubtitleToCurrentTime));
        row("shift left repeat", ready(Qt::Key_Left, shift, true), ignored());
        row("shift right", ready(Qt::Key_Right, shift),
            runWithResult(Command::AlignNextSubtitleToCurrentTime));
        row("shift right repeat", ready(Qt::Key_Right, shift, true), ignored());
    }
    void subtitleAlign() { comparePress(); }

    void formatTime_data() {
        QTest::addColumn<double>("seconds");
        QTest::addColumn<QString>("expected");
        QTest::newRow("zero") << 0.0 << QStringLiteral("0:00");
        QTest::newRow("negative") << -5.0 << QStringLiteral("0:00");
        QTest::newRow("nan") << std::numeric_limits<double>::quiet_NaN() << QStringLiteral("0:00");
        QTest::newRow("infinity") << std::numeric_limits<double>::infinity()
                                  << QStringLiteral("0:00");
        QTest::newRow("59.9") << 59.9 << QStringLiteral("0:59");
        QTest::newRow("60") << 60.0 << QStringLiteral("1:00");
        QTest::newRow("3599") << 3599.0 << QStringLiteral("59:59");
        QTest::newRow("3600") << 3600.0 << QStringLiteral("1:00:00");
        QTest::newRow("3661.5") << 3661.5 << QStringLiteral("1:01:01");
        QTest::newRow("36000") << 36000.0 << QStringLiteral("10:00:00");
    }
    void formatTime() {
        QFETCH(double, seconds);
        QFETCH(QString, expected);
        QCOMPARE(niratan::viewmodels::format_playback_time(seconds), expected);
    }
};

void TestPlayerKeyCommands::escape_closes_the_topmost_thing() {
    PlayerKeyPress press = fullScreen(ready(Qt::Key_Escape, Qt::NoModifier));
    press.lookup_open = press.speed_panel_open = press.inspector_open = true;
    QCOMPARE(decide_player_key_press(press), run(Command::CloseLookup));
    press.lookup_open = false;
    QCOMPARE(decide_player_key_press(press), run(Command::CloseSpeedPanel));
    press.speed_panel_open = false;
    QCOMPARE(decide_player_key_press(press), run(Command::CloseInspector));
    press.inspector_open = false;
    QCOMPARE(decide_player_key_press(press), run(Command::ExitFullScreen));
}

QTEST_APPLESS_MAIN(TestPlayerKeyCommands)
#include "tst_player_key_commands.moc"
