// SPDX-License-Identifier: GPL-3.0-or-later
//
// Tests for viewmodels/player/player_key_commands.h. The specification is
// the player page as it decided keys before the decision moved here:
// PlayerPage.qml `handleKey`, `Keys.onReleased`, `formatTime`,
// `formatDelay`, `volumeScrollAdjustment` and the clamps in `setVolume`,
// `handleVolumeScroll`, `setSubtitleDelay`, `setAudioDelay`,
// `applySubtitleDelay` and `applyAudioDelay`, which follow
// VideoPlayerScreen+Shortcuts.swift, VideoShortcutActions.swift,
// PlaybackEngine.swift `VideoTimeFormatter`, VideoPlayerScreen.swift
// `VideoVolumeScrollDelta.adjustment` and VideoPlayerScreen+OSD.swift
// `delayOSDValue`.

#include "viewmodels/player/player_key_commands.h"

#include <QMetaEnum>
#include <QTest>

#include <limits>
#include <optional>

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
    void shiftPress_data() {
        addColumns();
        const PlayerKeyDecision pressed = run(Command::SetShiftPressed, 1);
        row("ready", ready(Qt::Key_Shift, shift), pressed);
        row("no modifier bit", ready(Qt::Key_Shift, plain), pressed);
        row("repeat", ready(Qt::Key_Shift, shift, true), pressed);
        row("not ready", notReady(ready(Qt::Key_Shift, shift)), pressed);
        row("text field", textField(ready(Qt::Key_Shift, shift)), pressed);
        row("full screen", fullScreen(ready(Qt::Key_Shift, shift)), pressed);
        row("control alt meta", ready(Qt::Key_Shift, shift | control | alt | meta), pressed);
        row("not ready text field repeat",
            textField(notReady(ready(Qt::Key_Shift, shift | control, true))), pressed);
    }
    void shiftPress() { comparePress(); }

    void keyRelease_data() {
        QTest::addColumn<int>("key");
        QTest::addColumn<PlayerKeyDecision>("expected");
        QTest::newRow("shift") << int(Qt::Key_Shift) << run(Command::SetShiftPressed, 0);
        QTest::newRow("a") << int(Qt::Key_A) << ignored();
        QTest::newRow("escape") << int(Qt::Key_Escape) << ignored();
        QTest::newRow("control") << int(Qt::Key_Control) << ignored();
        QTest::newRow("space") << int(Qt::Key_Space) << ignored();
    }
    void keyRelease() {
        QFETCH(int, key);
        QFETCH(PlayerKeyDecision, expected);
        QCOMPARE(niratan::viewmodels::decide_player_key_release(key), expected);
    }

    void escape_data() {
        addColumns();
        const PlayerKeyDecision exit = run(Command::ExitFullScreen);
        row("full screen", fullScreen(ready(Qt::Key_Escape, plain)), exit);
        row("full screen repeat", fullScreen(ready(Qt::Key_Escape, plain, true)), swallowed());
        row("full screen control", fullScreen(ready(Qt::Key_Escape, control)), exit);
        row("full screen alt shift", fullScreen(ready(Qt::Key_Escape, alt | shift)), exit);
        row("full screen meta repeat", fullScreen(ready(Qt::Key_Escape, meta, true)), swallowed());
        row("full screen not ready", notReady(fullScreen(ready(Qt::Key_Escape, plain))), exit);
        row("full screen text field", textField(fullScreen(ready(Qt::Key_Escape, plain))), exit);
        row("full screen text field repeat",
            textField(fullScreen(ready(Qt::Key_Escape, plain, true))), swallowed());
        row("windowed", ready(Qt::Key_Escape, plain), ignored());
        row("windowed repeat", ready(Qt::Key_Escape, plain, true), ignored());
        row("windowed control", ready(Qt::Key_Escape, control), ignored());
        row("windowed not ready", notReady(ready(Qt::Key_Escape, plain)), ignored());
    }
    void escape() { comparePress(); }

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

    void controlOrMeta_data() {
        addColumns();
        row("control space", ready(Qt::Key_Space, control), ignored());
        row("meta left", ready(Qt::Key_Left, meta), ignored());
        row("meta left repeat", ready(Qt::Key_Left, meta, true), ignored());
        row("control alt comma", ready(Qt::Key_Comma, control | alt), ignored());
        row("control shift f", ready(Qt::Key_F, control | shift), ignored());
        row("control shift v", ready(Qt::Key_V, control | shift), ignored());
        row("control up", ready(Qt::Key_Up, control), ignored());
        row("meta m", ready(Qt::Key_M, meta), ignored());
        row("meta shift left", ready(Qt::Key_Left, meta | shift), ignored());
        row("control alt a", ready(Qt::Key_A, control | alt), ignored());
    }
    void controlOrMeta() { comparePress(); }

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

    void space_data() {
        addColumns();
        row("space", ready(Qt::Key_Space, plain), run(Command::TogglePause));
        row("space repeat", ready(Qt::Key_Space, plain, true), swallowed());
        row("keypad bit ignored", ready(Qt::Key_Space, keypad), run(Command::TogglePause));
    }
    void space() { comparePress(); }

    void seek_data() {
        addColumns();
        row("left", ready(Qt::Key_Left, plain), run(Command::Skip, -seekInterval));
        row("left repeat", ready(Qt::Key_Left, plain, true), run(Command::Skip, -seekInterval));
        row("right", ready(Qt::Key_Right, plain), run(Command::Skip, seekInterval));
        row("right repeat", ready(Qt::Key_Right, plain, true), run(Command::Skip, seekInterval));
        row("keypad left", ready(Qt::Key_Left, keypad), run(Command::Skip, -seekInterval));
        PlayerKeyPress shortLeft = ready(Qt::Key_Left, plain);
        shortLeft.seek_interval = 5;
        row("interval 5 left", shortLeft, run(Command::Skip, -5));
        PlayerKeyPress longRight = ready(Qt::Key_Right, plain, true);
        longRight.seek_interval = 30;
        row("interval 30 right repeat", longRight, run(Command::Skip, 30));
    }
    void seek() { comparePress(); }

    void volume_data() {
        addColumns();
        row("up", ready(Qt::Key_Up, plain), run(Command::AdjustVolume, 5));
        row("up repeat", ready(Qt::Key_Up, plain, true), run(Command::AdjustVolume, 5));
        row("down", ready(Qt::Key_Down, plain), run(Command::AdjustVolume, -5));
        row("down repeat", ready(Qt::Key_Down, plain, true), run(Command::AdjustVolume, -5));
    }
    void volume() { comparePress(); }

    void speed_data() {
        addColumns();
        row("bracket left", ready(Qt::Key_BracketLeft, plain), run(Command::AdjustSpeed, -0.1));
        row("bracket left repeat", ready(Qt::Key_BracketLeft, plain, true),
            run(Command::AdjustSpeed, -0.1));
        row("bracket right", ready(Qt::Key_BracketRight, plain), run(Command::AdjustSpeed, 0.1));
        row("bracket right repeat", ready(Qt::Key_BracketRight, plain, true),
            run(Command::AdjustSpeed, 0.1));
        row("backslash", ready(Qt::Key_Backslash, plain), run(Command::ResetSpeed));
        row("backslash repeat", ready(Qt::Key_Backslash, plain, true), run(Command::ResetSpeed));
    }
    void speed() { comparePress(); }

    void plainToggles_data() {
        addColumns();
        const struct {
            const char* name;
            int key;
            Command command;
        } toggles[] = {
            {"m", Qt::Key_M, Command::ToggleMute},
            {"v", Qt::Key_V, Command::ToggleSubtitles},
            {"s", Qt::Key_S, Command::CycleSubtitles},
            {"t", Qt::Key_T, Command::ToggleTranscript},
            {"f", Qt::Key_F, Command::ToggleFullScreen},
            {"l", Qt::Key_L, Command::ToggleLooping},
            {"r", Qt::Key_R, Command::RotateClockwise},
        };
        for (const auto& toggle : toggles) {
            QTest::addRow("%s", toggle.name) << ready(toggle.key, plain) << run(toggle.command);
            QTest::addRow("%s repeat", toggle.name)
                << ready(toggle.key, plain, true) << swallowed();
        }
        row("f in full screen", fullScreen(ready(Qt::Key_F, plain)),
            run(Command::ToggleFullScreen));
    }
    void plainToggles() { comparePress(); }

    void delays_data() {
        addColumns();
        row("alt comma", ready(Qt::Key_Comma, alt), run(Command::AdjustSubtitleDelay, -0.05));
        row("alt comma repeat", ready(Qt::Key_Comma, alt, true),
            run(Command::AdjustSubtitleDelay, -0.05));
        row("alt period", ready(Qt::Key_Period, alt), run(Command::AdjustSubtitleDelay, 0.05));
        row("alt period repeat", ready(Qt::Key_Period, alt, true),
            run(Command::AdjustSubtitleDelay, 0.05));
        row("alt shift comma", ready(Qt::Key_Comma, alt | shift),
            run(Command::AdjustAudioDelay, -0.5));
        row("alt shift comma repeat", ready(Qt::Key_Comma, alt | shift, true),
            run(Command::AdjustAudioDelay, -0.5));
        row("alt shift period", ready(Qt::Key_Period, alt | shift),
            run(Command::AdjustAudioDelay, 0.5));
        row("alt shift period repeat", ready(Qt::Key_Period, alt | shift, true),
            run(Command::AdjustAudioDelay, 0.5));
    }
    void delays() { comparePress(); }

    void resetSubtitleDelay_data() {
        addColumns();
        row("alt slash", ready(Qt::Key_Slash, alt), run(Command::SetSubtitleDelay, 0));
        row("alt slash repeat", ready(Qt::Key_Slash, alt, true), run(Command::SetSubtitleDelay, 0));
        row("alt shift slash", ready(Qt::Key_Slash, alt | shift), ignored());
        row("plain slash", ready(Qt::Key_Slash, plain), ignored());
    }
    void resetSubtitleDelay() { comparePress(); }

    void loopPoints_data() {
        addColumns();
        row("alt a", ready(Qt::Key_A, alt), run(Command::SetLoopA));
        row("alt a repeat", ready(Qt::Key_A, alt, true), swallowed());
        row("alt b", ready(Qt::Key_B, alt), run(Command::SetLoopB));
        row("alt b repeat", ready(Qt::Key_B, alt, true), swallowed());
        row("alt shift a", ready(Qt::Key_A, alt | shift), ignored());
        row("alt shift b", ready(Qt::Key_B, alt | shift), ignored());
        row("plain a", ready(Qt::Key_A, plain), ignored());
        row("plain b", ready(Qt::Key_B, plain), ignored());
    }
    void loopPoints() { comparePress(); }

    void unhandled_data() {
        addColumns();
        row("alt shift left", ready(Qt::Key_Left, alt | shift), ignored());
        row("alt shift left repeat", ready(Qt::Key_Left, alt | shift, true), ignored());
        row("alt shift right", ready(Qt::Key_Right, alt | shift), ignored());
        row("alt space", ready(Qt::Key_Space, alt), ignored());
        row("shift space", ready(Qt::Key_Space, shift), ignored());
        row("shift up", ready(Qt::Key_Up, shift), ignored());
        row("alt down", ready(Qt::Key_Down, alt), ignored());
        row("shift bracket left", ready(Qt::Key_BracketLeft, shift), ignored());
        row("alt backslash", ready(Qt::Key_Backslash, alt), ignored());
        row("alt m", ready(Qt::Key_M, alt), ignored());
        row("shift m", ready(Qt::Key_M, shift), ignored());
        row("shift s", ready(Qt::Key_S, shift), ignored());
        row("alt r", ready(Qt::Key_R, alt), ignored());
        row("shift comma", ready(Qt::Key_Comma, shift), ignored());
        row("plain comma", ready(Qt::Key_Comma, plain), ignored());
        row("plain period", ready(Qt::Key_Period, plain), ignored());
        row("q", ready(Qt::Key_Q, plain), ignored());
        row("q repeat", ready(Qt::Key_Q, plain, true), ignored());
    }
    void unhandled() { comparePress(); }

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

    void formatDelay_data() {
        QTest::addColumn<double>("seconds");
        QTest::addColumn<QString>("expected");
        QTest::newRow("zero") << 0.0 << QStringLiteral("0.00s");
        QTest::newRow("below threshold") << 0.0049 << QStringLiteral("0.00s");
        QTest::newRow("negative below threshold") << -0.0049 << QStringLiteral("0.00s");
        QTest::newRow("subtitle step") << 0.05 << QStringLiteral("+0.05s");
        QTest::newRow("negative audio step") << -0.5 << QStringLiteral("-0.50s");
        QTest::newRow("tie rounds up") << 0.125 << QStringLiteral("+0.13s");
        QTest::newRow("negative tie rounds away") << -0.125 << QStringLiteral("-0.13s");
        QTest::newRow("sixty") << 60.0 << QStringLiteral("+60.00s");
        QTest::newRow("below binary tie") << 1.005 << QStringLiteral("+1.00s");
    }
    void formatDelay() {
        QFETCH(double, seconds);
        QFETCH(QString, expected);
        QCOMPARE(niratan::viewmodels::format_playback_delay(seconds), expected);
    }

    void volumeScrollAdjustment_data() {
        QTest::addColumn<double>("deltaX");
        QTest::addColumn<double>("deltaY");
        QTest::addColumn<bool>("precise");
        QTest::addColumn<bool>("hasValue");
        QTest::addColumn<double>("value");
        const double nan = std::numeric_limits<double>::quiet_NaN();
        QTest::newRow("nan") << 0.0 << nan << false << false << 0.0;
        QTest::newRow("tiny precise") << 0.0 << 0.005 << true << false << 0.0;
        QTest::newRow("horizontal dominant") << 3.0 << 2.0 << false << false << 0.0;
        QTest::newRow("equal axes") << 2.0 << 2.0 << false << true << 5.0;
        QTest::newRow("wheel down") << 0.0 << -120.0 << false << true << -5.0;
        QTest::newRow("precise below step") << 0.0 << 0.15 << true << false << 0.0;
        QTest::newRow("precise smallest step") << 0.0 << 0.2 << true << true << 0.1;
        QTest::newRow("precise half") << 0.0 << -4.0 << true << true << -2.0;
        QTest::newRow("precise capped up") << 0.0 << 30.0 << true << true << 5.0;
        QTest::newRow("precise capped down") << 0.0 << -30.0 << true << true << -5.0;
    }
    void volumeScrollAdjustment() {
        QFETCH(double, deltaX);
        QFETCH(double, deltaY);
        QFETCH(bool, precise);
        QFETCH(bool, hasValue);
        QFETCH(double, value);
        const std::optional<double> adjustment =
            niratan::viewmodels::volume_scroll_adjustment(deltaX, deltaY, precise);
        QCOMPARE(adjustment.has_value(), hasValue);
        if (hasValue)
            QCOMPARE(*adjustment, value);
    }

    void volumeLevel_data() {
        QTest::addColumn<double>("requested");
        QTest::addColumn<double>("volume");
        QTest::addColumn<QString>("text");
        QTest::addColumn<double>("meter");
        QTest::newRow("above range") << 150.0 << 100.0 << QStringLiteral("100") << 1.0;
        QTest::newRow("below range") << -3.0 << 0.0 << QStringLiteral("0") << 0.0;
        QTest::newRow("half rounds up") << 42.5 << 42.5 << QStringLiteral("43") << 0.425;
        QTest::newRow("rounds down") << 42.4 << 42.4 << QStringLiteral("42") << 0.424;
        QTest::newRow("low half") << 0.5 << 0.5 << QStringLiteral("1") << 0.005;
    }
    void volumeLevel() {
        QFETCH(double, requested);
        QFETCH(double, volume);
        QFETCH(QString, text);
        QFETCH(double, meter);
        const niratan::viewmodels::VolumeLevel level = niratan::viewmodels::volume_level(requested);
        QCOMPARE(level.volume, volume);
        QCOMPARE(level.text, text);
        QCOMPARE(level.meter, meter);
    }

    void subtitleDelayClamp_data() {
        QTest::addColumn<double>("seconds");
        QTest::addColumn<double>("expected");
        QTest::newRow("above") << 75.0 << 60.0;
        QTest::newRow("below") << -61.0 << -60.0;
        QTest::newRow("upper bound") << 60.0 << 60.0;
        QTest::newRow("inside") << 0.3 << 0.3;
        QTest::newRow("inside audio range edge") << -45.0 << -45.0;
    }
    void subtitleDelayClamp() {
        QFETCH(double, seconds);
        QFETCH(double, expected);
        QCOMPARE(niratan::viewmodels::clamp_subtitle_delay(seconds), expected);
    }

    void audioDelayClamp_data() {
        QTest::addColumn<double>("seconds");
        QTest::addColumn<double>("expected");
        QTest::newRow("above") << 31.0 << 30.0;
        QTest::newRow("below") << -45.0 << -30.0;
        QTest::newRow("lower bound") << -30.0 << -30.0;
        QTest::newRow("inside") << 0.3 << 0.3;
    }
    void audioDelayClamp() {
        QFETCH(double, seconds);
        QFETCH(double, expected);
        QCOMPARE(niratan::viewmodels::clamp_audio_delay(seconds), expected);
    }

    // The singleton the page calls hands the same decisions and values to QML.
    void qmlBridge() {
        PlayerKeys keys;
        const QVariantMap skip =
            keys.keyPress(Qt::Key_Left, int(Qt::NoModifier), false, false, true, false, 7);
        QCOMPARE(skip.value(QStringLiteral("command")).toInt(), int(Command::Skip));
        QCOMPARE(skip.value(QStringLiteral("argument")).toDouble(), -7.0);
        QCOMPARE(skip.value(QStringLiteral("acceptance")).toInt(), int(Acceptance::Always));

        const QVariantMap mine = keys.keyPress(
            Qt::Key_Z, int(Qt::ControlModifier | Qt::ShiftModifier), true, false, true, false, 7);
        QCOMPARE(mine.value(QStringLiteral("command")).toInt(), int(Command::None));
        QCOMPARE(mine.value(QStringLiteral("acceptance")).toInt(), int(Acceptance::Always));

        const QVariantMap episode =
            keys.keyPress(Qt::Key_Right, int(Qt::ControlModifier | Qt::ShiftModifier), false, false,
                          true, false, 7);
        QCOMPARE(episode.value(QStringLiteral("command")).toInt(), int(Command::PlayNextEpisode));
        QCOMPARE(episode.value(QStringLiteral("acceptance")).toInt(), int(Acceptance::Result));

        const QVariantMap release = keys.keyRelease(Qt::Key_Shift);
        QCOMPARE(release.value(QStringLiteral("command")).toInt(), int(Command::SetShiftPressed));
        QCOMPARE(release.value(QStringLiteral("argument")).toDouble(), 0.0);
        QCOMPARE(release.value(QStringLiteral("acceptance")).toInt(), int(Acceptance::Always));

        QCOMPARE(keys.formatTime(3661.5), QStringLiteral("1:01:01"));
        QCOMPARE(keys.formatDelay(-0.5), QStringLiteral("-0.50s"));

        const QVariant step = keys.volumeScrollAdjustment(0, -4, true);
        QVERIFY(step.isValid());
        QCOMPARE(step.toDouble(), -2.0);
        QVERIFY(keys.volumeScrollAdjustment(3, 2, false).isNull());

        const QVariantMap level = keys.volumeLevel(150);
        QCOMPARE(level.value(QStringLiteral("volume")).toDouble(), 100.0);
        QCOMPARE(level.value(QStringLiteral("text")).toString(), QStringLiteral("100"));
        QCOMPARE(level.value(QStringLiteral("meter")).toDouble(), 1.0);

        QCOMPARE(keys.clampSubtitleDelay(75), 60.0);
        QCOMPARE(keys.clampAudioDelay(-45), -30.0);
    }
};

QTEST_APPLESS_MAIN(TestPlayerKeyCommands)
#include "tst_player_key_commands.moc"
