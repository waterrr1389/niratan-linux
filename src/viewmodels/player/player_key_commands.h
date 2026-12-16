// SPDX-License-Identifier: GPL-3.0-or-later
//
// The player page's keyboard decisions and the small value rules its
// commands share. Behaviour follows Features/Video/VideoPlayerScreen+Shortcuts.swift
// and VideoShortcutActions.swift for the keys, PlaybackEngine.swift
// `VideoTimeFormatter`, VideoPlayerScreen.swift `VideoVolumeScrollDelta.adjustment`
// and VideoPlayerScreen+OSD.swift `delayOSDValue` for the values, as the
// player page already applied them; the page keeps every command, its guard
// and its OSD text, and only asks here which command a key runs.
//
// Key press decision order (decide_player_key_press):
//   1. Shift: SetShiftPressed(1), accepted, in every state.
//   2. Escape while full screen, with any modifiers: accepted; a repeat runs
//      nothing, otherwise ExitFullScreen. Without full screen Escape falls
//      through like any other key and ends unhandled.
//   3. Playback not ready or a text field focused: nothing, not accepted.
//   4. Control+Shift+Z without Alt or Meta: accepted; MineCurrentSubtitle
//      unless repeated.
//   5. Control+Shift+Left/Right without Alt or Meta (Niratan-win's mapping of
//      Swift's Command+Shift arrows): a repeat runs nothing and is not
//      accepted; otherwise Play{Previous,Next}Episode, accepted with its
//      result.
//   6. Any other key with Control or Meta: nothing, not accepted.
//   7. Shift+F / Shift+V without Alt: ToggleSubtitleGapFastForward /
//      ToggleSecondarySubtitles, accepted; a repeat runs nothing and is not
//      accepted.
//   8. Alt+Left/Right without Shift: Seek{Previous,Next}SubtitleCue;
//      Shift+Left/Right without Alt: Align{Previous,Next}SubtitleToCurrentTime.
//      Both accepted with the command's result; a repeat runs nothing and is
//      not accepted.
//   9. Plain keys (neither Alt nor Shift): Space TogglePause (not on repeat);
//      Left/Right Skip by -/+ the seek interval; Up/Down AdjustVolume +5/-5;
//      [ and ] AdjustSpeed -/+0.1; backslash ResetSpeed; these repeat.
//      M ToggleMute, V ToggleSubtitles, S CycleSubtitles, T ToggleTranscript,
//      F ToggleFullScreen, L ToggleLooping, R RotateClockwise run only
//      without repeat. All are accepted, a repeat included.
//  10. Alt+, and Alt+. : with Shift AdjustAudioDelay -/+0.5, without it
//      AdjustSubtitleDelay -/+0.05; Alt+/ without Shift SetSubtitleDelay(0);
//      these repeat. Alt+A / Alt+B without Shift: SetLoopA / SetLoopB (the
//      page passes the current position) unless repeated. All accepted.
//  11. Anything else: nothing, not accepted.
// Modifier bits other than Alt, Shift, Control and Meta (keypad, group
// switch) are ignored.
//
// Key release (decide_player_key_release): Shift runs SetShiftPressed(0) and
// is accepted; every other release is not.
//
// A decision with acceptance Never leaves the event as Qt delivers it to a
// Keys handler, unaccepted.
//
// Values:
// - format_playback_time: non-finite or <= 0 gives "0:00"; otherwise whole seconds,
//   "m:ss" below an hour and "h:mm:ss" from one hour on.
// - format_playback_delay: "0.00s" when |v| < 0.005, else the sign ("+" when v > 0)
//   and |v| with two decimals, rounded from the exact binary value with a
//   true tie rounding up (JavaScript toFixed), then "s". NaN is not
//   reproduced: the page gave "-NaNs", and no normal input reaches it.
// - volume_scroll_adjustment: none for a non-finite dy, |dy| < 0.01 or
//   |dy| < |dx|; a wheel step is +5 or -5 by the sign of dy; a precise
//   scroll is dy * 0.5, none below 0.1 in magnitude, capped at +-5.
// - volume_level: the volume clamped to 0...100, its OSD text rounded half
//   up, and the meter volume / 100.
// - Subtitle delay clamps to -60...60 s, audio delay to -30...30 s.
//
// QML name: PlayerKeys, a singleton in the Niratan module.

#pragma once

#include <QObject>
#include <QString>
#include <QVariant>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <optional>

namespace niratan::viewmodels {

class PlayerKeys : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

   public:
    // Each command names the page function it runs.
    enum class Command {
        None,
        SetShiftPressed,  // argument 1 for pressed, 0 for released
        ExitFullScreen,
        MineCurrentSubtitle,
        PlayPreviousEpisode,
        PlayNextEpisode,
        ToggleSubtitleGapFastForward,
        ToggleSecondarySubtitles,
        SeekPreviousSubtitleCue,
        SeekNextSubtitleCue,
        AlignPreviousSubtitleToCurrentTime,
        AlignNextSubtitleToCurrentTime,
        TogglePause,
        Skip,          // argument: seconds
        AdjustVolume,  // argument: volume delta
        AdjustSpeed,   // argument: speed delta
        ResetSpeed,
        ToggleMute,
        ToggleSubtitles,
        CycleSubtitles,
        ToggleTranscript,
        ToggleFullScreen,
        ToggleLooping,
        RotateClockwise,
        AdjustSubtitleDelay,  // argument: seconds
        AdjustAudioDelay,     // argument: seconds
        SetSubtitleDelay,     // argument: seconds
        SetLoopA,
        SetLoopB,
    };
    Q_ENUM(Command)

    // How the page sets event.accepted: Never leaves it, Always sets it,
    // Result sets it to the command's boolean result.
    enum class Acceptance { Never, Always, Result };
    Q_ENUM(Acceptance)

    explicit PlayerKeys(QObject* parent = nullptr);

    // { command, argument, acceptance } for the page's key handlers.
    Q_INVOKABLE QVariantMap keyPress(int key, int modifiers, bool autoRepeat, bool fullScreen,
                                     bool playbackReady, bool textFieldFocused,
                                     int seekInterval) const;
    Q_INVOKABLE QVariantMap keyRelease(int key) const;

    Q_INVOKABLE QString formatTime(double seconds) const;
    Q_INVOKABLE QString formatDelay(double seconds) const;
    // A number, or null when the scroll changes nothing.
    Q_INVOKABLE QVariant volumeScrollAdjustment(double deltaX, double deltaY, bool precise) const;
    // { volume, text, meter }
    Q_INVOKABLE QVariantMap volumeLevel(double requested) const;
    Q_INVOKABLE double clampSubtitleDelay(double seconds) const;
    Q_INVOKABLE double clampAudioDelay(double seconds) const;
};

struct PlayerKeyPress {
    int key = 0;
    Qt::KeyboardModifiers modifiers;
    bool auto_repeat = false;
    bool full_screen = false;
    bool playback_ready = false;
    bool text_field_focused = false;
    // Whole seconds, as the page floors videoSeekInterval.
    int seek_interval = 0;
};

struct PlayerKeyDecision {
    PlayerKeys::Command command = PlayerKeys::Command::None;
    double argument = 0;
    PlayerKeys::Acceptance acceptance = PlayerKeys::Acceptance::Never;

    bool operator==(const PlayerKeyDecision&) const = default;
};

struct VolumeLevel {
    double volume = 0;
    QString text;
    double meter = 0;

    bool operator==(const VolumeLevel&) const = default;
};

PlayerKeyDecision decide_player_key_press(const PlayerKeyPress& press);
PlayerKeyDecision decide_player_key_release(int key);

QString format_playback_time(double seconds);
QString format_playback_delay(double seconds);
std::optional<double> volume_scroll_adjustment(double delta_x, double delta_y, bool precise);
VolumeLevel volume_level(double requested);
double clamp_subtitle_delay(double seconds);
double clamp_audio_delay(double seconds);

}  // namespace niratan::viewmodels
