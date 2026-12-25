// SPDX-License-Identifier: GPL-3.0-or-later

#include "global_settings.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QUrl>

#include <algorithm>
#include <cmath>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "models/json_fields.h"
#include "services/storage/app_roots.h"
#include "services/storage/json_file.h"

namespace niratan::settings {
namespace {

using statistics::DailyTargetType;
using statistics::StatisticsAutostartMode;
using statistics::StatisticsTargetSettings;

const auto kEnableStatistics = QStringLiteral("enableStatistics");
const auto kAutostartMode = QStringLiteral("statisticsAutostartMode");
const auto kResetTime = QStringLiteral("statisticsResetTime");
const auto kResetMigrated = QStringLiteral("statisticsResetTimeMigratedToMinutes");
const auto kTargetType = QStringLiteral("dailyStatisticsTargetType");
const auto kCharacterTarget = QStringLiteral("dailyStatisticsCharacterTarget");
const auto kDurationTarget = QStringLiteral("dailyStatisticsDurationTargetMinutes");
const auto kWeeklyDays = QStringLiteral("weeklyStatisticsTargetDays");
const auto kEnableSasayaki = QStringLiteral("enableSasayaki");
const auto kSasayakiAutoScroll = QStringLiteral("sasayakiAutoScroll");
const auto kSasayakiAutoPause = QStringLiteral("sasayakiAutoPause");
const auto kSasayakiSkipControls = QStringLiteral("sasayakiSkipControls");
const auto kSasayakiTextColor = QStringLiteral("sasayakiTextColor");
const auto kSasayakiBackgroundColor = QStringLiteral("sasayakiBackgroundColor");
const auto kSasayakiDarkTextColor = QStringLiteral("sasayakiDarkTextColor");
const auto kSasayakiDarkBackgroundColor = QStringLiteral("sasayakiDarkBackgroundColor");
const auto kPreferredAudioSource = QStringLiteral("preferredAudioSource");
const auto kAudioSources = QStringLiteral("audioSources");
const auto kEnableLocalAudio = QStringLiteral("enableLocalAudio");
const auto kAudioAutoplay = QStringLiteral("audioEnableAutoplay");
const auto kAudioPlaybackMode = QStringLiteral("audioPlaybackMode");
const auto kInterfaceAnimationSpeed = QStringLiteral("interfaceAnimationSpeed");
const auto kInterfaceColorSource = QStringLiteral("interfaceColorSource");
const auto kInterfaceColorStyle = QStringLiteral("interfaceColorStyle");
const auto kInterfaceColorSeed = QStringLiteral("interfaceColorSeed");
const auto kInterfaceColorWallpaper = QStringLiteral("interfaceColorWallpaper");
const auto kInterfaceGlassStyle = QStringLiteral("interfaceGlassStyle");
const auto kInterfaceGlassTint = QStringLiteral("interfaceGlassTint");
const auto kMainWindowWidth = QStringLiteral("mainWindowWidth");
const auto kMainWindowHeight = QStringLiteral("mainWindowHeight");
const auto kMainWindowMaximized = QStringLiteral("mainWindowMaximized");
constexpr double kMinimumAnimationSpeed = 0.5;
constexpr double kMaximumAnimationSpeed = 2;
constexpr double kAnimationSpeedStep = 0.25;

QString id_text(std::string_view id) {
    return QString::fromUtf8(id.data(), qsizetype(id.size()));
}

std::optional<std::vector<dictionary::AudioSource>> decode_audio_sources(const QJsonValue& value) {
    if (!value.isArray()) {
        return std::nullopt;
    }
    std::vector<dictionary::AudioSource> sources;
    for (const auto& item : value.toArray()) {
        const auto object = item.toObject();
        const auto name = object.value(QStringLiteral("name"));
        const auto url = object.value(QStringLiteral("url"));
        const auto enabled = object.value(QStringLiteral("isEnabled"));
        const auto builtin = object.value(QStringLiteral("isDefault"));
        if (!name.isString() || !url.isString() || !enabled.isBool() || !builtin.isBool()) {
            return std::nullopt;
        }
        sources.push_back({name.toString().toStdString(), url.toString().toStdString(),
                           enabled.toBool(), builtin.toBool()});
    }
    return sources;
}

QJsonArray encode_audio_sources(const std::vector<dictionary::AudioSource>& sources) {
    QJsonArray values;
    for (const auto& source : sources) {
        values.append(QJsonObject{{QStringLiteral("name"), id_text(source.name)},
                                  {QStringLiteral("url"), id_text(source.url)},
                                  {QStringLiteral("isEnabled"), source.is_enabled},
                                  {QStringLiteral("isDefault"), source.is_default}});
    }
    return values;
}

std::vector<dictionary::AudioSource>
synchronize_local(const std::vector<dictionary::AudioSource>& sources, bool enabled) {
    const auto legacy = dictionary::legacy_local_audio_urls();
    return dictionary::synchronizing_local_source(
        sources, enabled, dictionary::local_audio_source(), {legacy.begin(), legacy.end()});
}

bool valid_playback_mode(std::string_view mode) {
    return mode == "interrupt" || mode == "duck" || mode == "mix";
}

std::string preferred_audio_source_from(const QJsonObject& object) {
    const auto text = object.value(kPreferredAudioSource).toString().toStdString();
    return GlobalSettings::valid_preferred_audio_source(text) ? text : std::string{};
}

std::vector<dictionary::AudioSource> stored_audio_sources(const QJsonObject& object) {
    const auto fallback = dictionary::default_audio_source();
    if (object.contains(kAudioSources)) {
        if (auto sources = decode_audio_sources(object.value(kAudioSources))) {
            return std::move(*sources);
        }
    } else if (auto url = preferred_audio_source_from(object);
               !url.empty() && url != fallback.url) {
        return {{"Preferred", std::move(url), true, false}, fallback};
    }
    return {fallback};
}

struct DocumentRead {
    LoadStatus status = LoadStatus::missing;
    QJsonObject object;
    std::string error;
};

DocumentRead read_document(const std::filesystem::path& file) {
    const storage::JsonReadResult read = storage::read_json_file(file);
    DocumentRead result;
    if (read.status == storage::JsonReadStatus::missing) {
        return result;
    }
    if (read.status == storage::JsonReadStatus::invalid) {
        result.status = LoadStatus::invalid;
        result.error = read.error;
        return result;
    }
    if (!read.document.isObject()) {
        result.status = LoadStatus::invalid;
        result.error = "expected a JSON object";
        return result;
    }
    result.status = LoadStatus::success;
    result.object = read.document.object();
    return result;
}

// A stored string is normalized; a missing key or any other JSON type gives the
// key's default.
std::string color_value(const QJsonObject& object, const QString& key,
                        const std::string& fallback) {
    const QJsonValue value = object.value(key);
    if (!value.isString()) {
        return fallback;
    }
    return sasayaki::sasayaki_color_hex(value.toString().toStdString()).value_or(fallback);
}

// The value a colour save writes: the codec's normalization of the input, or
// nothing when it does not decode, in which case the save fails.
std::optional<QString> normalized_color(std::string_view hex) {
    const std::optional<std::string> normalized = sasayaki::sasayaki_color_hex(hex);
    if (!normalized.has_value()) {
        return std::nullopt;
    }
    return QString::fromStdString(*normalized);
}

std::optional<color::Rgba> opaque_color(const QJsonValue& value) {
    auto color = color::parse_hex(value.toString().toStdString());
    if (color) {
        color->alpha = 255;
    }
    return color;
}

QString opaque_hex(color::Rgba color) {
    color.alpha = 255;
    return QString::fromStdString(color::hex_string(color));
}

}  // namespace

StatisticsAutostartMode autostart_mode_from_id(std::string_view id) {
    for (const auto mode : {StatisticsAutostartMode::page_turn, StatisticsAutostartMode::on}) {
        if (id == statistics::autostart_mode_id(mode)) {
            return mode;
        }
    }
    return StatisticsAutostartMode::off;
}

GlobalSettings GlobalSettings::at_data_root() {
    const auto root = storage::data_root();
    // An empty root means HOME is unavailable; disable storage rather than
    // reading and writing a relative path in the process working directory,
    // matching the same guard in PlaybackHistory::at_data_root.
    return GlobalSettings(root.empty() ? std::filesystem::path{} : root / "settings.json");
}

GlobalSettings::GlobalSettings(std::filesystem::path file) : file_(std::move(file)) {}

StatisticsPreferencesLoad GlobalSettings::statistics_preferences() const {
    const DocumentRead read = read_document(file_);
    StatisticsPreferencesLoad load;
    load.status = read.status;
    load.error = read.error;
    const QJsonObject& object = read.object;
    load.preferences.enabled = object.value(kEnableStatistics).toBool(false);
    load.preferences.autostart_mode =
        autostart_mode_from_id(object.value(kAutostartMode).toString().toStdString());
    load.preferences.reset_minutes = statistics::normalized_reset_minutes(
        json::integer_value(object.value(kResetTime)).value_or(0));
    return load;
}

StatisticsTargetSettings GlobalSettings::statistics_targets() const {
    const QJsonObject object = read_document(file_).object;
    StatisticsTargetSettings targets;
    if (object.value(kTargetType).toString() ==
        id_text(statistics::daily_target_type_id(DailyTargetType::duration))) {
        targets.daily_target_type = DailyTargetType::duration;
    }
    targets.daily_character_target = json::integer_value(object.value(kCharacterTarget))
                                         .value_or(targets.daily_character_target);
    targets.daily_duration_target_minutes = json::integer_value(object.value(kDurationTarget))
                                                .value_or(targets.daily_duration_target_minutes);
    targets.weekly_target_days =
        json::integer_value(object.value(kWeeklyDays)).value_or(targets.weekly_target_days);
    return targets.clamped();
}

StoreError GlobalSettings::save_statistics_enabled(bool enabled) {
    return write(QJsonObject{{kEnableStatistics, enabled}});
}

StoreError GlobalSettings::save_statistics_autostart_mode(StatisticsAutostartMode mode) {
    return write(QJsonObject{{kAutostartMode, id_text(statistics::autostart_mode_id(mode))}});
}

StoreError GlobalSettings::save_statistics_reset_minutes(int minutes) {
    return write(QJsonObject{{kResetTime, statistics::normalized_reset_minutes(minutes)},
                             {kResetMigrated, true}});
}

StoreError GlobalSettings::save_statistics_targets(const StatisticsTargetSettings& targets) {
    const StatisticsTargetSettings clamped = targets.clamped();
    return write(QJsonObject{
        {kTargetType, id_text(statistics::daily_target_type_id(clamped.daily_target_type))},
        {kCharacterTarget, clamped.daily_character_target},
        {kDurationTarget, clamped.daily_duration_target_minutes},
        {kWeeklyDays, clamped.weekly_target_days},
    });
}

sasayaki::SasayakiSettings GlobalSettings::sasayaki_settings() const {
    const QJsonObject object = read_document(file_).object;
    sasayaki::SasayakiSettings settings;
    settings.enable = object.value(kEnableSasayaki).toBool(settings.enable);
    settings.auto_scroll = object.value(kSasayakiAutoScroll).toBool(settings.auto_scroll);
    settings.auto_pause = object.value(kSasayakiAutoPause).toBool(settings.auto_pause);
    settings.skip_controls = object.value(kSasayakiSkipControls).toBool(settings.skip_controls);
    settings.text_color = color_value(object, kSasayakiTextColor, settings.text_color);
    settings.background_color =
        color_value(object, kSasayakiBackgroundColor, settings.background_color);
    settings.dark_text_color =
        color_value(object, kSasayakiDarkTextColor, settings.dark_text_color);
    settings.dark_background_color =
        color_value(object, kSasayakiDarkBackgroundColor, settings.dark_background_color);
    return settings;
}

StoreError GlobalSettings::save_enable_sasayaki(bool enabled) {
    return write(QJsonObject{{kEnableSasayaki, enabled}});
}

StoreError GlobalSettings::save_sasayaki_auto_scroll(bool enabled) {
    return write(QJsonObject{{kSasayakiAutoScroll, enabled}});
}

StoreError GlobalSettings::save_sasayaki_auto_pause(bool enabled) {
    return write(QJsonObject{{kSasayakiAutoPause, enabled}});
}

StoreError GlobalSettings::save_sasayaki_skip_controls(bool enabled) {
    return write(QJsonObject{{kSasayakiSkipControls, enabled}});
}

StoreError GlobalSettings::save_sasayaki_text_color(std::string_view hex) {
    const std::optional<QString> normalized = normalized_color(hex);
    if (!normalized.has_value()) {
        return StoreError::io_error;
    }
    return write(QJsonObject{{kSasayakiTextColor, *normalized}});
}

StoreError GlobalSettings::save_sasayaki_background_color(std::string_view hex) {
    const std::optional<QString> normalized = normalized_color(hex);
    if (!normalized.has_value()) {
        return StoreError::io_error;
    }
    return write(QJsonObject{{kSasayakiBackgroundColor, *normalized}});
}

StoreError GlobalSettings::save_sasayaki_dark_text_color(std::string_view hex) {
    const std::optional<QString> normalized = normalized_color(hex);
    if (!normalized.has_value()) {
        return StoreError::io_error;
    }
    return write(QJsonObject{{kSasayakiDarkTextColor, *normalized}});
}

StoreError GlobalSettings::save_sasayaki_dark_background_color(std::string_view hex) {
    const std::optional<QString> normalized = normalized_color(hex);
    if (!normalized.has_value()) {
        return StoreError::io_error;
    }
    return write(QJsonObject{{kSasayakiDarkBackgroundColor, *normalized}});
}

std::string GlobalSettings::preferred_audio_source() const {
    return preferred_audio_source_from(read_document(file_).object);
}

AudioSettings GlobalSettings::audio_settings() const {
    const auto object = read_document(file_).object;
    AudioSettings result;
    result.enable_local_audio = object.value(kEnableLocalAudio).toBool();
    result.sources = synchronize_local(stored_audio_sources(object), result.enable_local_audio);
    result.autoplay = object.value(kAudioAutoplay).toBool();
    if (auto mode = object.value(kAudioPlaybackMode).toString().toStdString();
        valid_playback_mode(mode)) {
        result.playback_mode = std::move(mode);
    }
    return result;
}

StoreError GlobalSettings::save_audio_sources(const std::vector<dictionary::AudioSource>& sources) {
    return write(QJsonObject{{kAudioSources, encode_audio_sources(sources)}});
}

StoreError GlobalSettings::save_enable_local_audio(bool enabled) {
    const auto sources =
        synchronize_local(stored_audio_sources(read_document(file_).object), enabled);
    return write(
        QJsonObject{{kEnableLocalAudio, enabled}, {kAudioSources, encode_audio_sources(sources)}});
}

StoreError GlobalSettings::save_audio_autoplay(bool enabled) {
    return write(QJsonObject{{kAudioAutoplay, enabled}});
}

StoreError GlobalSettings::save_audio_playback_mode(std::string_view mode) {
    if (!valid_playback_mode(mode)) {
        return StoreError::io_error;
    }
    return write(QJsonObject{{kAudioPlaybackMode, id_text(mode)}});
}

bool GlobalSettings::valid_preferred_audio_source(std::string_view source) {
    if (source.empty()) {
        return true;
    }
    if (!source.contains("{term}")) {
        return false;
    }
    QString expanded = id_text(source);
    expanded.replace(QStringLiteral("{term}"), QStringLiteral("word"));
    expanded.replace(QStringLiteral("{reading}"), QStringLiteral("reading"));
    const QUrl url(expanded, QUrl::StrictMode);
    if (url.scheme() != QStringLiteral("http") && url.scheme() != QStringLiteral("https")) {
        return false;
    }
    return url.isValid() && !url.host().isEmpty() && url.userInfo().isEmpty() && !url.hasFragment();
}

std::optional<std::int64_t> GlobalSettings::last_dictionary_update() const {
    const auto value = read_document(file_).object.value(QStringLiteral("lastDictionaryUpdate"));
    const auto number = value.toInteger(-1);
    if (number == -1 && value.toInteger(0) != -1) {
        return std::nullopt;
    }
    return number;
}

StoreError GlobalSettings::save_last_dictionary_update(std::int64_t epoch_seconds) {
    return write(QJsonObject{
        {QStringLiteral("lastDictionaryUpdate"), QJsonValue(static_cast<qint64>(epoch_seconds))}});
}

std::string_view sync_mode_id(SyncMode mode) {
    return mode == SyncMode::manual ? "Manual" : "Auto";
}
std::string_view sync_provider_id(SyncProvider provider) {
    return provider == SyncProvider::ttu ? "ttu" : "gdrive";
}
SyncPreferences GlobalSettings::sync_preferences() const {
    const auto object = read_document(file_).object;
    SyncPreferences result;
    result.enabled = object.value("enableSync").toBool();
    result.mode =
        object.value("syncMode").toString() == "Manual" ? SyncMode::manual : SyncMode::automatic;
    result.auto_sync = object.value("enableAutoSync").toBool();
    result.google_client_id = object.value("googleClientId").toString().toStdString();
    const auto provider = object.value("syncProvider").toString();
    if (provider != "gdrive" &&
        (provider == "ttu" || result.enabled || !result.google_client_id.empty())) {
        result.provider = SyncProvider::ttu;
    }
    result.upload_books = object.value("syncUploadBooks").toBool(true);
    result.statistics_sync = object.value("statisticsEnableSync").toBool();
    result.statistics_mode = object.value("statisticsSyncMode").toString() == "Replace"
        ? statistics::StatisticsSyncMode::replace
        : statistics::StatisticsSyncMode::merge;
    result.sasayaki_sync = object.value("sasayakiEnableSync").toBool();
    return result;
}
StoreError GlobalSettings::save_sync_enabled(bool enabled) {
    return write({{"enableSync", enabled}});
}
StoreError GlobalSettings::save_sync_mode(SyncMode mode) {
    return write({{"syncMode", id_text(sync_mode_id(mode))}});
}
StoreError GlobalSettings::save_auto_sync(bool enabled) {
    return write({{"enableAutoSync", enabled}});
}
StoreError GlobalSettings::save_google_client_id(std::string_view id) {
    return write({{"googleClientId", id_text(id)}});
}
StoreError GlobalSettings::save_sync_provider(SyncProvider provider) {
    return write({{"syncProvider", id_text(sync_provider_id(provider))}});
}
StoreError GlobalSettings::save_sync_upload_books(bool enabled) {
    return write({{"syncUploadBooks", enabled}});
}
StoreError GlobalSettings::save_statistics_enable_sync(bool enabled) {
    return write({{"statisticsEnableSync", enabled}});
}
StoreError GlobalSettings::save_statistics_sync_mode(statistics::StatisticsSyncMode mode) {
    return write({{"statisticsSyncMode",
                   mode == statistics::StatisticsSyncMode::replace ? QStringLiteral("Replace")
                                                                   : QStringLiteral("Merge")}});
}
StoreError GlobalSettings::save_sasayaki_enable_sync(bool enabled) {
    return write({{"sasayakiEnableSync", enabled}});
}

double snapped_interface_animation_speed(double speed) {
    if (!std::isfinite(speed)) {
        return 1;
    }
    return std::round(std::clamp(speed, kMinimumAnimationSpeed, kMaximumAnimationSpeed) /
                      kAnimationSpeedStep) *
        kAnimationSpeedStep;
}

double GlobalSettings::interface_animation_speed() const {
    const QJsonValue value = read_document(file_).object.value(kInterfaceAnimationSpeed);
    if (!value.isDouble()) {
        return 1;
    }
    const double speed = value.toDouble();
    if (!(speed >= kMinimumAnimationSpeed && speed <= kMaximumAnimationSpeed)) {
        return 1;
    }
    return snapped_interface_animation_speed(speed);
}

StoreError GlobalSettings::save_interface_animation_speed(double speed) {
    if (!std::isfinite(speed)) {
        return StoreError::io_error;
    }
    return write(QJsonObject{{kInterfaceAnimationSpeed, snapped_interface_animation_speed(speed)}});
}

std::string_view interface_color_source_id(InterfaceColorSource source) {
    switch (source) {
        case InterfaceColorSource::wallpaper:
            return "Wallpaper";
        case InterfaceColorSource::custom:
            return "Custom";
        case InterfaceColorSource::off:
            break;
    }
    return "Off";
}

InterfaceColorSource interface_color_source_from_id(std::string_view id) {
    for (const auto source : {InterfaceColorSource::wallpaper, InterfaceColorSource::custom}) {
        if (id == interface_color_source_id(source)) {
            return source;
        }
    }
    return InterfaceColorSource::off;
}

std::string_view palette_style_id(color::PaletteStyle style) {
    return style == color::PaletteStyle::vivid ? "Vivid" : "Soft";
}

color::PaletteStyle palette_style_from_id(std::string_view id) {
    return id == palette_style_id(color::PaletteStyle::vivid) ? color::PaletteStyle::vivid
                                                              : color::PaletteStyle::soft;
}

InterfaceColorPreferences GlobalSettings::interface_colors() const {
    const QJsonObject object = read_document(file_).object;
    InterfaceColorPreferences result;
    result.source = interface_color_source_from_id(
        object.value(kInterfaceColorSource).toString().toStdString());
    result.style =
        palette_style_from_id(object.value(kInterfaceColorStyle).toString().toStdString());
    result.custom_seed =
        opaque_color(object.value(kInterfaceColorSeed)).value_or(result.custom_seed);
    return result;
}

StoreError GlobalSettings::save_interface_colors(const InterfaceColorPreferences& preferences) {
    return write(QJsonObject{
        {kInterfaceColorSource, id_text(interface_color_source_id(preferences.source))},
        {kInterfaceColorStyle, id_text(palette_style_id(preferences.style))},
        {kInterfaceColorSeed, opaque_hex(preferences.custom_seed)},
    });
}

std::optional<color::Rgba> GlobalSettings::interface_wallpaper_color() const {
    return opaque_color(read_document(file_).object.value(kInterfaceColorWallpaper));
}

StoreError GlobalSettings::save_interface_wallpaper_color(const std::optional<color::Rgba>& color) {
    return write(QJsonObject{{kInterfaceColorWallpaper, color ? opaque_hex(*color) : QString()}});
}

std::string_view glass_style_id(GlassStyle style) {
    switch (style) {
        case GlassStyle::off:
            return "Off";
        case GlassStyle::drop:
            return "Drop";
        case GlassStyle::glass:
            break;
    }
    return "Glass";
}

GlassStyle glass_style_from_id(std::string_view id) {
    for (const auto style : {GlassStyle::off, GlassStyle::drop}) {
        if (id == glass_style_id(style)) {
            return style;
        }
    }
    return GlassStyle::glass;
}

GlassPreferences GlobalSettings::interface_glass() const {
    const QJsonObject object = read_document(file_).object;
    GlassPreferences result;
    result.style = glass_style_from_id(object.value(kInterfaceGlassStyle).toString().toStdString());
    result.tint = std::clamp(object.value(kInterfaceGlassTint).toDouble(result.tint), 0.0, 1.0);
    return result;
}

StoreError GlobalSettings::save_interface_glass(const GlassPreferences& preferences) {
    if (!std::isfinite(preferences.tint)) {
        return StoreError::io_error;
    }
    return write(QJsonObject{{kInterfaceGlassStyle, id_text(glass_style_id(preferences.style))},
                             {kInterfaceGlassTint, std::clamp(preferences.tint, 0.0, 1.0)}});
}

MainWindowState GlobalSettings::main_window() const {
    const QJsonObject object = read_document(file_).object;
    MainWindowState state;
    state.width = object.value(kMainWindowWidth).toInt();
    state.height = object.value(kMainWindowHeight).toInt();
    if (state.width <= 0 || state.height <= 0) {
        state.width = state.height = 0;
    }
    state.maximized = object.value(kMainWindowMaximized).toBool();
    return state;
}

StoreError GlobalSettings::save_main_window(const MainWindowState& state) {
    return write(QJsonObject{{kMainWindowWidth, state.width},
                             {kMainWindowHeight, state.height},
                             {kMainWindowMaximized, state.maximized}});
}

StoreError GlobalSettings::write(const QJsonObject& values) {
    if (file_.empty()) {
        return StoreError::io_error;
    }
    DocumentRead read = read_document(file_);
    if (read.status == LoadStatus::invalid) {
        return StoreError::io_error;
    }
    for (auto it = values.constBegin(); it != values.constEnd(); ++it) {
        read.object.insert(it.key(), it.value());
    }
    return storage::write_json_file(file_, QJsonDocument(read.object)) ? StoreError::none
                                                                       : StoreError::io_error;
}

}  // namespace niratan::settings
