// SPDX-License-Identifier: GPL-3.0-or-later

#include "player_key_commands.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <string>

namespace niratan::viewmodels {

namespace {

using Command = PlayerKeys::Command;
using Acceptance = PlayerKeys::Acceptance;

PlayerKeyDecision run(Command command, double argument = 0) {
    return {command, argument, Acceptance::Always};
}

PlayerKeyDecision run_with_result(Command command) {
    return {command, 0, Acceptance::Result};
}

// Accepted, nothing runs.
PlayerKeyDecision swallowed() {
    return {Command::None, 0, Acceptance::Always};
}

// Not accepted, nothing runs.
PlayerKeyDecision ignored() {
    return {Command::None, 0, Acceptance::Never};
}

// A command that runs once per physical press; its repeat is still accepted.
PlayerKeyDecision once(Command command, bool repeat) {
    return repeat ? swallowed() : run(command);
}

// A command whose acceptance is its result; its repeat is neither run nor
// accepted.
PlayerKeyDecision once_with_result(Command command, bool repeat) {
    return repeat ? ignored() : run_with_result(command);
}

// Plain keys: neither Alt nor Shift (Control and Meta are already excluded).
PlayerKeyDecision decide_plain(int key, bool repeat, int seek_interval) {
    switch (key) {
        case Qt::Key_Space:
            return once(Command::TogglePause, repeat);
        case Qt::Key_Left:
            return run(Command::Skip, -seek_interval);
        case Qt::Key_Right:
            return run(Command::Skip, seek_interval);
        case Qt::Key_Up:
            return run(Command::AdjustVolume, 5);
        case Qt::Key_Down:
            return run(Command::AdjustVolume, -5);
        case Qt::Key_BracketLeft:
            return run(Command::AdjustSpeed, -0.1);
        case Qt::Key_BracketRight:
            return run(Command::AdjustSpeed, 0.1);
        case Qt::Key_Backslash:
            return run(Command::ResetSpeed);
        case Qt::Key_M:
            return once(Command::ToggleMute, repeat);
        case Qt::Key_V:
            return once(Command::ToggleSubtitles, repeat);
        case Qt::Key_S:
            return once(Command::CycleSubtitles, repeat);
        case Qt::Key_T:
            return once(Command::ToggleTranscript, repeat);
        case Qt::Key_F:
            return once(Command::ToggleFullScreen, repeat);
        case Qt::Key_L:
            return once(Command::ToggleLooping, repeat);
        case Qt::Key_R:
            return once(Command::RotateClockwise, repeat);
        default:
            return ignored();
    }
}

// Alt held, Control and Meta not; Shift may be held.
PlayerKeyDecision decide_alt(int key, bool shift, bool repeat) {
    switch (key) {
        case Qt::Key_Left:
            return shift ? ignored() : once_with_result(Command::SeekPreviousSubtitleCue, repeat);
        case Qt::Key_Right:
            return shift ? ignored() : once_with_result(Command::SeekNextSubtitleCue, repeat);
        case Qt::Key_Comma:
            return shift ? run(Command::AdjustAudioDelay, -0.5)
                         : run(Command::AdjustSubtitleDelay, -0.05);
        case Qt::Key_Period:
            return shift ? run(Command::AdjustAudioDelay, 0.5)
                         : run(Command::AdjustSubtitleDelay, 0.05);
        case Qt::Key_Slash:
            return shift ? ignored() : run(Command::SetSubtitleDelay, 0);
        case Qt::Key_A:
            return shift ? ignored() : once(Command::SetLoopA, repeat);
        case Qt::Key_B:
            return shift ? ignored() : once(Command::SetLoopB, repeat);
        default:
            return ignored();
    }
}

// Shift held, Alt, Control and Meta not.
PlayerKeyDecision decide_shift(int key, bool repeat) {
    switch (key) {
        case Qt::Key_F:
            return repeat ? ignored() : run(Command::ToggleSubtitleGapFastForward);
        case Qt::Key_V:
            return repeat ? ignored() : run(Command::ToggleSecondarySubtitles);
        case Qt::Key_Left:
            return once_with_result(Command::AlignPreviousSubtitleToCurrentTime, repeat);
        case Qt::Key_Right:
            return once_with_result(Command::AlignNextSubtitleToCurrentTime, repeat);
        default:
            return ignored();
    }
}

QVariantMap decision_map(const PlayerKeyDecision& decision) {
    return {
        {QStringLiteral("command"), static_cast<int>(decision.command)},
        {QStringLiteral("argument"), decision.argument},
        {QStringLiteral("acceptance"), static_cast<int>(decision.acceptance)},
    };
}

QString two_digits(long long value) {
    return QString::number(value).rightJustified(2, QLatin1Char('0'));
}

// |value| with two decimals as JavaScript's toFixed(2) gives it: the exact
// binary value is rounded, and a true tie rounds up. The value is finite and
// below 1e21, where toFixed switches to exponent notation.
QString fixed_two_decimals(double magnitude) {
    // Every finite double has a finite decimal expansion; 1100 digits hold
    // the longest one, so the text below is exact rather than rounded.
    std::array<char, 1500> buffer{};
    const auto [end, error] = std::to_chars(buffer.data(), buffer.data() + buffer.size(), magnitude,
                                            std::chars_format::fixed, 1100);
    if (error != std::errc())
        return QString::number(magnitude, 'f', 2);
    std::string text(buffer.data(), end);
    const std::size_t point = text.find('.');
    const bool round_up = text[point + 3] >= '5';
    std::string digits = text.substr(0, point) + text.substr(point + 1, 2);
    if (round_up) {
        std::size_t index = digits.size();
        while (index > 0) {
            --index;
            if (digits[index] == '9') {
                digits[index] = '0';
            } else {
                ++digits[index];
                break;
            }
        }
        if (index == 0 && digits[0] == '0')
            digits.insert(digits.begin(), '1');
    }
    const std::size_t integer_length = digits.size() - 2;
    return QString::fromStdString(digits.substr(0, integer_length) + "." +
                                  digits.substr(integer_length));
}

}  // namespace

PlayerKeys::PlayerKeys(QObject* parent) : QObject(parent) {}

QVariantMap PlayerKeys::keyPress(int key, int modifiers, bool autoRepeat, bool fullScreen,
                                 bool playbackReady, bool textFieldFocused,
                                 int seekInterval) const {
    PlayerKeyPress press;
    press.key = key;
    press.modifiers = Qt::KeyboardModifiers::fromInt(modifiers);
    press.auto_repeat = autoRepeat;
    press.full_screen = fullScreen;
    press.playback_ready = playbackReady;
    press.text_field_focused = textFieldFocused;
    press.seek_interval = seekInterval;
    return decision_map(decide_player_key_press(press));
}

QVariantMap PlayerKeys::keyRelease(int key) const {
    return decision_map(decide_player_key_release(key));
}

QString PlayerKeys::formatTime(double seconds) const {
    return format_playback_time(seconds);
}

QString PlayerKeys::formatDelay(double seconds) const {
    return format_playback_delay(seconds);
}

QVariant PlayerKeys::volumeScrollAdjustment(double deltaX, double deltaY, bool precise) const {
    const std::optional<double> adjustment = volume_scroll_adjustment(deltaX, deltaY, precise);
    // QML receives null, not undefined, when the scroll changes nothing.
    return adjustment ? QVariant(*adjustment) : QVariant::fromValue(nullptr);
}

QVariantMap PlayerKeys::volumeLevel(double requested) const {
    const VolumeLevel level = volume_level(requested);
    return {
        {QStringLiteral("volume"), level.volume},
        {QStringLiteral("text"), level.text},
        {QStringLiteral("meter"), level.meter},
    };
}

double PlayerKeys::clampSubtitleDelay(double seconds) const {
    return clamp_subtitle_delay(seconds);
}

double PlayerKeys::clampAudioDelay(double seconds) const {
    return clamp_audio_delay(seconds);
}

PlayerKeyDecision decide_player_key_press(const PlayerKeyPress& press) {
    const int key = press.key;
    const bool repeat = press.auto_repeat;
    if (key == Qt::Key_Shift)
        return run(Command::SetShiftPressed, 1);
    if (key == Qt::Key_Escape && press.full_screen)
        return once(Command::ExitFullScreen, repeat);
    if (!press.playback_ready || press.text_field_focused)
        return ignored();

    const bool alt = press.modifiers.testFlag(Qt::AltModifier);
    const bool shift = press.modifiers.testFlag(Qt::ShiftModifier);
    const bool control = press.modifiers.testFlag(Qt::ControlModifier);
    const bool meta = press.modifiers.testFlag(Qt::MetaModifier);
    if (control && shift && !alt && !meta) {
        if (key == Qt::Key_Z)
            return once(Command::MineCurrentSubtitle, repeat);
        if (key == Qt::Key_Left)
            return once_with_result(Command::PlayPreviousEpisode, repeat);
        if (key == Qt::Key_Right)
            return once_with_result(Command::PlayNextEpisode, repeat);
    }
    if (control || meta)
        return ignored();
    if (alt)
        return decide_alt(key, shift, repeat);
    if (shift)
        return decide_shift(key, repeat);
    return decide_plain(key, repeat, press.seek_interval);
}

PlayerKeyDecision decide_player_key_release(int key) {
    return key == Qt::Key_Shift ? run(Command::SetShiftPressed, 0) : ignored();
}

QString format_playback_time(double seconds) {
    if (!std::isfinite(seconds) || seconds <= 0)
        return QStringLiteral("0:00");
    const auto total = static_cast<long long>(std::floor(seconds));
    const long long hours = total / 3600;
    const long long minutes = (total % 3600) / 60;
    const long long remainder = total % 60;
    if (hours > 0)
        return QString::number(hours) + u':' + two_digits(minutes) + u':' + two_digits(remainder);
    return QString::number(minutes) + u':' + two_digits(remainder);
}

QString format_playback_delay(double seconds) {
    const double magnitude = std::abs(seconds);
    if (magnitude < 0.005)
        return QStringLiteral("0.00s");
    const QChar sign = seconds > 0 ? u'+' : u'-';
    // The page's toFixed spelled non-finite values out; no normal input
    // reaches them.
    if (std::isnan(magnitude))
        return sign + QStringLiteral("NaNs");
    if (std::isinf(magnitude))
        return sign + QStringLiteral("Infinitys");
    return sign + fixed_two_decimals(magnitude) + u's';
}

std::optional<double> volume_scroll_adjustment(double delta_x, double delta_y, bool precise) {
    if (!std::isfinite(delta_y) || std::abs(delta_y) < 0.01 ||
        std::abs(delta_y) < std::abs(delta_x))
        return std::nullopt;
    if (!precise)
        return delta_y > 0 ? 5.0 : -5.0;
    const double step = delta_y * 0.5;
    if (std::abs(step) < 0.1)
        return std::nullopt;
    return std::clamp(step, -5.0, 5.0);
}

VolumeLevel volume_level(double requested) {
    const double volume = std::clamp(requested, 0.0, 100.0);
    if (std::isnan(volume))
        return {volume, QStringLiteral("NaN"), volume};
    // JavaScript Math.round: halves round up.
    const auto rounded = static_cast<long long>(std::floor(volume + 0.5));
    return {volume, QString::number(rounded), volume / 100};
}

double clamp_subtitle_delay(double seconds) {
    return std::clamp(seconds, -60.0, 60.0);
}

double clamp_audio_delay(double seconds) {
    return std::clamp(seconds, -30.0, 30.0);
}

}  // namespace niratan::viewmodels
