// SPDX-License-Identifier: GPL-3.0-or-later
//
// The global settings document, <data root>/settings.json.
//
// This is the only code that reads or writes the statistics keys of
// settings.json; the video keys in the same document belong to
// player/video_settings.h, which follows the same merge and damaged-document
// rules. Each key is decoded here once, so every caller sees the same value:
//
//   enableStatistics                      bool, default false
//   statisticsAutostartMode               "Off" | "Page Turn" | "On", default
//                                         "Off"; any other string is "Off"
//   statisticsResetTime                   int minutes, normalized to 0..1439,
//                                         default 0
//   dailyStatisticsTargetType             "characters" | "duration", default
//                                         "characters"
//   dailyStatisticsCharacterTarget        int, default 5000, snapped
//   dailyStatisticsDurationTargetMinutes  int, default 30, snapped
//   weeklyStatisticsTargetDays            int, default 4, clamped to 1..7
//   enableSasayaki                        bool, default false
//   sasayakiAutoScroll                    bool, default true
//   sasayakiAutoPause                     bool, default true
//   sasayakiSkipControls                  bool, default false
//   sasayakiTextColor                     hex string, default "#000000"
//   sasayakiBackgroundColor               hex string, default "#87CFFA66"
//   sasayakiDarkTextColor                 hex string, default "#FFFFFF"
//   sasayakiDarkBackgroundColor           hex string, default "#87CFFA66"
//   interfaceAnimationSpeed               number, 0.5..2 in steps of 0.25,
//                                         default 1
//   interfaceColorSource                  "Off" | "Wallpaper" | "Custom",
//                                         default "Off"; any other string is
//                                         "Off"
//   interfaceColorStyle                   "Soft" | "Vivid", default "Soft"; any
//                                         other string is "Soft"
//   interfaceColorSeed                    "#RRGGBB", default "#4285F4"
//   interfaceColorWallpaper               "#RRGGBB", or "" when the wallpaper
//                                         has no colour; the wallpaper's
//                                         colour when it was last read
//   interfaceGlassStyle                   "Off" | "Glass" | "Drop", default
//                                         "Glass"; any other string is "Glass"
//   interfaceGlassTint                    number, 0 (clear) to 1 (tinted),
//                                         default 0.5; clamped
//
//   mainWindowWidth, mainWindowHeight     int, the main window's normal size
//                                         when it last closed; no default
//   mainWindowMaximized                   bool, default false
//
// The mainWindow, interfaceColor and interfaceGlass keys are Linux-only too,
// neither synced nor per profile.
//
// interfaceAnimationSpeed is Linux-only; it is not synced and not per
// profile. A value that is not a JSON number, or a number outside
// 0.5..2 before snapping, reads as 1; a number inside the range snaps to the
// nearest step. Its save clamps and snaps the input instead.
//
// The colour keys hold strings; sasayaki_settings() normalizes them with
// sasayaki::sasayaki_color_hex and applies the key's default when one does not
// decode. A colour save writes the normalized value of its input, not the
// input string; an input that does not decode writes nothing and fails.
//
// A key holding the wrong JSON type reads as absent. A missing document reads
// as the defaults. A damaged document, or one that is not a JSON object, reads
// as the defaults with status invalid and is never rewritten: every write
// fails until the user repairs it. A write replaces only the keys it names and
// keeps every other key; the whole document is written atomically.
//
// Reads never write. statisticsResetTime is always read as minutes, never
// migrated from hours. Saving it also sets
// statisticsResetTimeMigratedToMinutes, for compatibility with the macOS app.

#pragma once

#include <filesystem>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "models/color/color_hex.h"
#include "models/color/interface_palette.h"
#include "models/dictionary/audio_source.h"
#include "models/sasayaki/sasayaki_settings.h"
#include "models/statistics/statistics.h"
#include "services/settings/settings_status.h"

class QJsonObject;

namespace niratan::settings {

// The URL is the ID, and an invalid entry invalidates the entire stored list.
// Only an absent list permits legacy migration. Reads normalize the Local row
// without writing; changing its enable flag saves the normalized list and the
// flag together.
struct AudioSettings {
    std::vector<dictionary::AudioSource> sources{dictionary::default_audio_source()};
    bool enable_local_audio = false;
    bool autoplay = false;
    std::string playback_mode = "interrupt";

    bool operator==(const AudioSettings&) const = default;
};

struct StatisticsPreferences {
    bool enabled = false;
    statistics::StatisticsAutostartMode autostart_mode = statistics::StatisticsAutostartMode::off;
    int reset_minutes = 0;

    bool operator==(const StatisticsPreferences&) const = default;
};

struct StatisticsPreferencesLoad {
    LoadStatus status = LoadStatus::missing;
    StatisticsPreferences preferences;
    // Empty unless status is invalid.
    std::string error;
};

// The persisted autostart value; an unknown value is off.
statistics::StatisticsAutostartMode autostart_mode_from_id(std::string_view id);

// Clamps to 0.5..2, then rounds to the nearest 0.25 step, ties away from
// zero (1.125 gives 1.25). A non-finite input gives 1.
double snapped_interface_animation_speed(double speed);

enum class InterfaceColorSource { off, wallpaper, custom };
std::string_view interface_color_source_id(InterfaceColorSource source);
InterfaceColorSource interface_color_source_from_id(std::string_view id);
std::string_view palette_style_id(color::PaletteStyle style);
color::PaletteStyle palette_style_from_id(std::string_view id);

struct InterfaceColorPreferences {
    InterfaceColorSource source = InterfaceColorSource::off;
    color::PaletteStyle style = color::PaletteStyle::soft;
    // Kept while another source is chosen.
    color::Rgba custom_seed{0x42, 0x85, 0xF4};

    bool operator==(const InterfaceColorPreferences&) const = default;
};

enum class GlassStyle { off, glass, drop };
std::string_view glass_style_id(GlassStyle style);
GlassStyle glass_style_from_id(std::string_view id);

struct GlassPreferences {
    GlassStyle style = GlassStyle::glass;
    double tint = 0.5;

    bool operator==(const GlassPreferences&) const = default;
};

// The main window as it last closed: its size while not maximised, 0 when none
// is stored, and whether it was maximised.
struct MainWindowState {
    int width = 0;
    int height = 0;
    bool maximized = false;

    bool operator==(const MainWindowState&) const = default;
};

enum class SyncMode { automatic, manual };
enum class SyncProvider { gdrive, ttu };
std::string_view sync_mode_id(SyncMode mode);
std::string_view sync_provider_id(SyncProvider provider);

struct SyncPreferences {
    bool enabled = false;
    SyncMode mode = SyncMode::automatic;
    bool auto_sync = false;
    std::string google_client_id;
    SyncProvider provider = SyncProvider::gdrive;
    bool upload_books = true;
    bool statistics_sync = false;
    statistics::StatisticsSyncMode statistics_mode = statistics::StatisticsSyncMode::merge;
    bool sasayaki_sync = false;

    bool operator==(const SyncPreferences&) const = default;
};

class GlobalSettings {
   public:
    // <data root>/settings.json under storage::data_root().
    static GlobalSettings at_data_root();

    explicit GlobalSettings(std::filesystem::path file);

    StatisticsPreferencesLoad statistics_preferences() const;
    // Always clamped; a missing or damaged document gives the defaults.
    statistics::StatisticsTargetSettings statistics_targets() const;

    StoreError save_statistics_enabled(bool enabled);
    StoreError save_statistics_autostart_mode(statistics::StatisticsAutostartMode mode);
    // Normalizes before writing and sets the minutes migration flag.
    StoreError save_statistics_reset_minutes(int minutes);
    // Clamps before writing; the four target keys are written together.
    StoreError save_statistics_targets(const statistics::StatisticsTargetSettings& targets);

    // A missing or damaged document gives the defaults listed above.
    sasayaki::SasayakiSettings sasayaki_settings() const;
    StoreError save_enable_sasayaki(bool enabled);
    StoreError save_sasayaki_auto_scroll(bool enabled);
    StoreError save_sasayaki_auto_pause(bool enabled);
    StoreError save_sasayaki_skip_controls(bool enabled);
    // Writes the normalized hex value of `hex`; a value that does not decode
    // is rejected without writing.
    StoreError save_sasayaki_text_color(std::string_view hex);
    StoreError save_sasayaki_background_color(std::string_view hex);
    StoreError save_sasayaki_dark_text_color(std::string_view hex);
    StoreError save_sasayaki_dark_background_color(std::string_view hex);

    // One optional Yomitan JSON source, tried before the built-in source.
    // Empty disables it. Nonempty templates need HTTP(S), a host and {term}.
    std::string preferred_audio_source() const;
    static bool valid_preferred_audio_source(std::string_view source);
    AudioSettings audio_settings() const;
    StoreError save_audio_sources(const std::vector<dictionary::AudioSource>& sources);
    StoreError save_enable_local_audio(bool enabled);
    StoreError save_audio_autoplay(bool enabled);
    StoreError save_audio_playback_mode(std::string_view mode);
    // Absent until an update run succeeds.
    std::optional<std::int64_t> last_dictionary_update() const;
    StoreError save_last_dictionary_update(std::int64_t epoch_seconds);
    SyncPreferences sync_preferences() const;
    StoreError save_sync_enabled(bool enabled);
    StoreError save_sync_mode(SyncMode mode);
    StoreError save_auto_sync(bool enabled);
    StoreError save_google_client_id(std::string_view id);
    StoreError save_sync_provider(SyncProvider provider);
    StoreError save_sync_upload_books(bool enabled);
    StoreError save_statistics_enable_sync(bool enabled);
    StoreError save_statistics_sync_mode(statistics::StatisticsSyncMode mode);
    StoreError save_sasayaki_enable_sync(bool enabled);

    // The interface animation speed; 1 for anything but a stored
    // number within 0.5..2.
    double interface_animation_speed() const;
    // Writes snapped_interface_animation_speed(speed); a non-finite input
    // writes nothing and fails.
    StoreError save_interface_animation_speed(double speed);

    InterfaceColorPreferences interface_colors() const;
    // The seed is stored without its alpha.
    StoreError save_interface_colors(const InterfaceColorPreferences& preferences);
    // The wallpaper's last colour; nullopt when it had none or was never read.
    std::optional<color::Rgba> interface_wallpaper_color() const;
    StoreError save_interface_wallpaper_color(const std::optional<color::Rgba>& color);

    GlassPreferences interface_glass() const;
    // Clamps the tint; a non-finite one writes nothing and fails.
    StoreError save_interface_glass(const GlassPreferences& preferences);

    MainWindowState main_window() const;
    StoreError save_main_window(const MainWindowState& state);

   private:
    StoreError write(const QJsonObject& values);

    std::filesystem::path file_;
};

}  // namespace niratan::settings
