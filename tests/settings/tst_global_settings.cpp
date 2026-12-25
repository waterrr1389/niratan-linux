// SPDX-License-Identifier: GPL-3.0-or-later

#include "services/settings/global_settings.h"

#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>

#include "models/sasayaki/sasayaki_settings.h"
#include "models/statistics/statistics.h"
#include "../support/file_io.h"

using niratan::sasayaki::SasayakiSettings;
using niratan::settings::autostart_mode_from_id;
using niratan::settings::GlassPreferences;
using niratan::settings::GlassStyle;
using niratan::settings::GlobalSettings;
using niratan::settings::InterfaceColorPreferences;
using niratan::settings::InterfaceColorSource;
using niratan::settings::LoadStatus;
using niratan::settings::MainWindowState;
using niratan::settings::StatisticsPreferences;
using niratan::settings::StoreError;
using niratan::statistics::DailyTargetType;
using niratan::statistics::StatisticsAutostartMode;
using niratan::statistics::StatisticsTargetSettings;

namespace {

std::filesystem::path settings_file(const QTemporaryDir& dir) {
    return std::filesystem::path(dir.path().toStdString()) / "settings.json";
}

using niratan::test::read_object;
using niratan::test::read_text;
using niratan::test::write_text;

}  // namespace

class GlobalSettingsTest : public QObject {
    Q_OBJECT

   private slots:
    void last_dictionary_update_is_an_optional_epoch_second() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = settings_file(dir);
        GlobalSettings settings(path);
        QVERIFY(!settings.last_dictionary_update());
        write_text(path, R"({"customCSS":"p{}","lastDictionaryUpdate":3.5})");
        QVERIFY(!settings.last_dictionary_update());
        constexpr std::int64_t epoch = 4'102'444'800;
        QCOMPARE(settings.save_last_dictionary_update(epoch), StoreError::none);
        QCOMPARE(settings.last_dictionary_update(), std::optional<std::int64_t>(epoch));
        QCOMPARE(read_object(path).value("lastDictionaryUpdate").toInteger(), epoch);
        QCOMPARE(read_object(path).value("customCSS").toString(), QStringLiteral("p{}"));
    }

    void sync_preferences_follow_user_config() {
        using namespace niratan::settings;
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = settings_file(dir);
        GlobalSettings store(path);
        QCOMPARE(store.sync_preferences(), SyncPreferences{});
        write_text(
            path,
            R"({"enableSync":true,"syncMode":"unknown","enableAutoSync":true,"googleClientId":" test ","syncProvider":42,"syncUploadBooks":false,"statisticsEnableSync":true,"statisticsSyncMode":"Replace","sasayakiEnableSync":true})");
        const auto actual = store.sync_preferences();
        QVERIFY(actual.enabled && actual.auto_sync && actual.statistics_sync &&
                actual.sasayaki_sync);
        QVERIFY(!actual.upload_books);
        QCOMPARE(actual.google_client_id, " test ");
        QCOMPARE(actual.provider, SyncProvider::ttu);
        QCOMPARE(actual.mode, SyncMode::automatic);
        QCOMPARE(actual.statistics_mode, niratan::statistics::StatisticsSyncMode::replace);
        write_text(path, R"({"googleClientId":"only"})");
        QCOMPARE(store.sync_preferences().provider, SyncProvider::ttu);
        write_text(path, R"({"enableSync":true})");
        QCOMPARE(store.sync_preferences().provider, SyncProvider::ttu);
        write_text(
            path,
            R"({"enableSync":"yes","syncUploadBooks":"no","googleClientId":42,"statisticsSyncMode":"unknown"})");
        const auto fallback = store.sync_preferences();
        QVERIFY(!fallback.enabled);
        QVERIFY(fallback.upload_books);
        QVERIFY(fallback.google_client_id.empty());
        QCOMPARE(fallback.statistics_mode, niratan::statistics::StatisticsSyncMode::merge);
    }

    void sync_writes_preserve_unrelated_keys_and_reject_damage() {
        using namespace niratan::settings;
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = settings_file(dir);
        GlobalSettings store(path);
        write_text(path, R"({"other":17})");
        const auto update = [&](const char* key, const QJsonValue& value, auto save) {
            const auto before = read_object(path);
            QCOMPARE(save(), StoreError::none);
            auto expected = before;
            expected.insert(QLatin1StringView(key), value);
            QCOMPARE(read_object(path), expected);
        };
        update("enableSync", true, [&] { return store.save_sync_enabled(true); });
        update("syncMode", "Manual", [&] { return store.save_sync_mode(SyncMode::manual); });
        update("enableAutoSync", true, [&] { return store.save_auto_sync(true); });
        update("googleClientId", " raw ", [&] { return store.save_google_client_id(" raw "); });
        update("syncProvider", "ttu", [&] { return store.save_sync_provider(SyncProvider::ttu); });
        update("syncUploadBooks", false, [&] { return store.save_sync_upload_books(false); });
        update("statisticsEnableSync", true,
               [&] { return store.save_statistics_enable_sync(true); });
        update("statisticsSyncMode", "Replace", [&] {
            return store.save_statistics_sync_mode(
                niratan::statistics::StatisticsSyncMode::replace);
        });
        update("sasayakiEnableSync", true, [&] { return store.save_sasayaki_enable_sync(true); });
        write_text(path, "{broken");
        QCOMPARE(store.sync_preferences(), SyncPreferences{});
        QCOMPARE(store.save_sync_enabled(true), StoreError::io_error);
        QCOMPARE(read_text(path), "{broken");
    }

    void autostartModeFromId_data() {
        QTest::addColumn<QString>("id");
        QTest::addColumn<int>("expected");
        QTest::newRow("off") << "Off" << int(StatisticsAutostartMode::off);
        QTest::newRow("page turn") << "Page Turn" << int(StatisticsAutostartMode::page_turn);
        QTest::newRow("on") << "On" << int(StatisticsAutostartMode::on);
        QTest::newRow("lower case") << "on" << int(StatisticsAutostartMode::off);
        QTest::newRow("empty") << "" << int(StatisticsAutostartMode::off);
    }

    void autostartModeFromId() {
        QFETCH(QString, id);
        QFETCH(int, expected);
        QCOMPARE(int(autostart_mode_from_id(id.toStdString())), expected);
    }

    void preferences_missingFile_areDefaults() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto load = GlobalSettings(settings_file(dir)).statistics_preferences();
        QCOMPARE(load.status, LoadStatus::missing);
        QCOMPARE(load.preferences, StatisticsPreferences{});
        QVERIFY(!std::filesystem::exists(settings_file(dir)));
    }

    void preferences_storedValues() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        write_text(settings_file(dir),
                   R"({"enableStatistics":true,"statisticsAutostartMode":"Page Turn",)"
                   R"("statisticsResetTime":90,"other":1})");
        const auto load = GlobalSettings(settings_file(dir)).statistics_preferences();
        QCOMPARE(load.status, LoadStatus::success);
        QCOMPARE(load.preferences,
                 (StatisticsPreferences{true, StatisticsAutostartMode::page_turn, 90}));
    }

    void preferences_resetTimeIsNormalizedWithoutWriting() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const std::string text = R"({"statisticsResetTime":5000})";
        write_text(settings_file(dir), text);
        const auto load = GlobalSettings(settings_file(dir)).statistics_preferences();
        QCOMPARE(load.preferences.reset_minutes, 1439);
        QCOMPARE(read_text(settings_file(dir)), text);

        write_text(settings_file(dir), R"({"statisticsResetTime":-3})");
        QCOMPARE(
            GlobalSettings(settings_file(dir)).statistics_preferences().preferences.reset_minutes,
            0);
    }

    // A value of another JSON type reads as absent and takes the default.
    void preferences_wrongTypesFallBack() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        write_text(settings_file(dir),
                   R"({"enableStatistics":"yes","statisticsAutostartMode":1,)"
                   R"("statisticsResetTime":"90"})");
        const auto load = GlobalSettings(settings_file(dir)).statistics_preferences();
        QCOMPARE(load.status, LoadStatus::success);
        QCOMPARE(load.preferences, StatisticsPreferences{});

        write_text(settings_file(dir), R"({"statisticsResetTime":90.5})");
        QCOMPARE(
            GlobalSettings(settings_file(dir)).statistics_preferences().preferences.reset_minutes,
            0);
    }

    void preferences_damagedFileIsInvalidAndKept() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        write_text(settings_file(dir), "{bad json");
        const auto load = GlobalSettings(settings_file(dir)).statistics_preferences();
        QCOMPARE(load.status, LoadStatus::invalid);
        QVERIFY(!load.error.empty());
        QCOMPARE(load.preferences, StatisticsPreferences{});
        QCOMPARE(read_text(settings_file(dir)), std::string("{bad json"));
    }

    void targets_missingFile_areDefaults() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const StatisticsTargetSettings targets =
            GlobalSettings(settings_file(dir)).statistics_targets();
        QCOMPARE(targets.daily_target_type, DailyTargetType::characters);
        QCOMPARE(targets.daily_character_target, 5000);
        QCOMPARE(targets.daily_duration_target_minutes, 30);
        QCOMPARE(targets.weekly_target_days, 4);
    }

    void targets_storedValuesAreSnapped() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        write_text(settings_file(dir),
                   R"({"dailyStatisticsTargetType":"duration",)"
                   R"("dailyStatisticsCharacterTarget":1260,)"
                   R"("dailyStatisticsDurationTargetMinutes":999,)"
                   R"("weeklyStatisticsTargetDays":0})");
        const StatisticsTargetSettings targets =
            GlobalSettings(settings_file(dir)).statistics_targets();
        QCOMPARE(targets.daily_target_type, DailyTargetType::duration);
        QCOMPARE(targets.daily_character_target,
                 StatisticsTargetSettings::snap_character_target(1260));
        QCOMPARE(targets.daily_duration_target_minutes, 240);
        QCOMPARE(targets.weekly_target_days, 1);
    }

    void targets_unknownTypeIsCharacters() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        write_text(settings_file(dir), R"({"dailyStatisticsTargetType":"Duration"})");
        QCOMPARE(GlobalSettings(settings_file(dir)).statistics_targets().daily_target_type,
                 DailyTargetType::characters);
    }

    void save_createsDocument() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        GlobalSettings settings(settings_file(dir));
        QCOMPARE(settings.save_statistics_enabled(true), StoreError::none);
        QCOMPARE(settings.save_statistics_autostart_mode(StatisticsAutostartMode::on),
                 StoreError::none);
        const QJsonObject object = read_object(settings_file(dir));
        QCOMPARE(object.value(QStringLiteral("enableStatistics")).toBool(), true);
        QCOMPARE(object.value(QStringLiteral("statisticsAutostartMode")).toString(),
                 QStringLiteral("On"));
        QCOMPARE(settings.statistics_preferences().preferences,
                 (StatisticsPreferences{true, StatisticsAutostartMode::on, 0}));
    }

    // A save normalizes and sets the migration flag.
    void saveResetMinutes_normalizesAndMarksMigrated() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        GlobalSettings settings(settings_file(dir));
        QCOMPARE(settings.save_statistics_reset_minutes(2000), StoreError::none);
        const QJsonObject object = read_object(settings_file(dir));
        QCOMPARE(object.value(QStringLiteral("statisticsResetTime")).toInt(), 1439);
        QCOMPARE(object.value(QStringLiteral("statisticsResetTimeMigratedToMinutes")).toBool(),
                 true);
    }

    void saveTargets_writesClampedValues() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        GlobalSettings settings(settings_file(dir));
        StatisticsTargetSettings targets;
        targets.daily_target_type = DailyTargetType::duration;
        targets.daily_character_target = 100;
        targets.daily_duration_target_minutes = 45;
        targets.weekly_target_days = 9;
        QCOMPARE(settings.save_statistics_targets(targets), StoreError::none);
        const QJsonObject object = read_object(settings_file(dir));
        QCOMPARE(object.value(QStringLiteral("dailyStatisticsTargetType")).toString(),
                 QStringLiteral("duration"));
        QCOMPARE(object.value(QStringLiteral("dailyStatisticsCharacterTarget")).toInt(), 500);
        QCOMPARE(object.value(QStringLiteral("dailyStatisticsDurationTargetMinutes")).toInt(), 45);
        QCOMPARE(object.value(QStringLiteral("weeklyStatisticsTargetDays")).toInt(), 7);
    }

    void save_damagedFileFailsAndKeepsBytes() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        write_text(settings_file(dir), "{bad json");
        GlobalSettings settings(settings_file(dir));
        QCOMPARE(settings.save_statistics_enabled(true), StoreError::io_error);
        QCOMPARE(settings.save_statistics_targets({}), StoreError::io_error);
        QCOMPARE(read_text(settings_file(dir)), std::string("{bad json"));

        write_text(settings_file(dir), "[1]");
        QCOMPARE(settings.save_statistics_reset_minutes(10), StoreError::io_error);
        QCOMPARE(read_text(settings_file(dir)), std::string("[1]"));
    }

    void sasayaki_storedValues() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QJsonObject stored{
            {"enableSasayaki", true},
            {"sasayakiAutoScroll", false},
            {"sasayakiAutoPause", false},
            {"sasayakiSkipControls", true},
            {"sasayakiTextColor", "#112233"},
            {"sasayakiBackgroundColor", "#44556677"},
            {"sasayakiDarkTextColor", "#FFFFFF"},
            {"sasayakiDarkBackgroundColor", "#00000000"},
            {"other", 1},
        };
        write_text(settings_file(dir),
                   QJsonDocument(stored).toJson(QJsonDocument::Compact).toStdString());
        const SasayakiSettings settings = GlobalSettings(settings_file(dir)).sasayaki_settings();
        QCOMPARE(settings.enable, true);
        QCOMPARE(settings.auto_scroll, false);
        QCOMPARE(settings.auto_pause, false);
        QCOMPARE(settings.skip_controls, true);
        QCOMPARE(QString::fromStdString(settings.text_color), QStringLiteral("#112233"));
        QCOMPARE(QString::fromStdString(settings.background_color), QStringLiteral("#44556677"));
        QCOMPARE(QString::fromStdString(settings.dark_text_color), QStringLiteral("#FFFFFF"));
        QCOMPARE(QString::fromStdString(settings.dark_background_color),
                 QStringLiteral("#00000000"));
    }

    // A non-boolean toggle and a non-string colour read as absent.
    void sasayaki_wrongTypesFallBack() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        write_text(settings_file(dir),
                   R"({"enableSasayaki":"true","sasayakiAutoScroll":1,)"
                   R"("sasayakiAutoPause":null,"sasayakiSkipControls":0,)"
                   R"("sasayakiTextColor":12,"sasayakiBackgroundColor":{},)"
                   R"("sasayakiDarkTextColor":true,"sasayakiDarkBackgroundColor":[]})");
        QCOMPARE(GlobalSettings(settings_file(dir)).sasayaki_settings(), SasayakiSettings{});
    }

    // Stored colours are normalized on read and the file is not
    // rewritten.
    void sasayaki_colorsAreNormalized() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QJsonObject source{
            {"sasayakiTextColor", "  #abc\n"},
            {"sasayakiBackgroundColor", "#112233FF"},
            {"sasayakiDarkTextColor", "ffff"},
            {"sasayakiDarkBackgroundColor", "1234"},
        };
        const std::string text = QJsonDocument(source).toJson(QJsonDocument::Compact).toStdString();
        write_text(settings_file(dir), text);
        const SasayakiSettings settings = GlobalSettings(settings_file(dir)).sasayaki_settings();
        QCOMPARE(QString::fromStdString(settings.text_color), QStringLiteral("#AABBCC"));
        QCOMPARE(QString::fromStdString(settings.background_color), QStringLiteral("#112233"));
        QCOMPARE(QString::fromStdString(settings.dark_text_color), QStringLiteral("#FFFFFF"));
        QCOMPARE(QString::fromStdString(settings.dark_background_color),
                 QStringLiteral("#11223344"));
        QCOMPARE(read_text(settings_file(dir)), text);

        const QJsonObject invalidColors{
            {"sasayakiTextColor", "nope"},
            {"sasayakiDarkTextColor", "#1234567"},
        };
        write_text(settings_file(dir),
                   QJsonDocument(invalidColors).toJson(QJsonDocument::Compact).toStdString());
        const SasayakiSettings fallback = GlobalSettings(settings_file(dir)).sasayaki_settings();
        QCOMPARE(QString::fromStdString(fallback.text_color), QStringLiteral("#000000"));
        QCOMPARE(QString::fromStdString(fallback.dark_text_color), QStringLiteral("#FFFFFF"));
    }

    // A damaged or non-object document reads as the defaults and is
    // never rewritten.
    void sasayaki_damagedFileGivesDefaultsAndKeepsBytes() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        write_text(settings_file(dir), "{bad json");
        QCOMPARE(GlobalSettings(settings_file(dir)).sasayaki_settings(), SasayakiSettings{});
        QCOMPARE(read_text(settings_file(dir)), std::string("{bad json"));

        write_text(settings_file(dir), "[1,2]");
        QCOMPARE(GlobalSettings(settings_file(dir)).sasayaki_settings(), SasayakiSettings{});
        QCOMPARE(read_text(settings_file(dir)), std::string("[1,2]"));
    }

    // Each toggle writes its own JSON boolean and keeps every other key.
    void saveSasayakiToggles_createDocumentAndKeepOtherKeys() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        write_text(settings_file(dir), R"({"customCSS":"p{}"})");
        GlobalSettings settings(settings_file(dir));
        QCOMPARE(settings.save_enable_sasayaki(true), StoreError::none);
        QCOMPARE(settings.save_sasayaki_auto_scroll(false), StoreError::none);
        QCOMPARE(settings.save_sasayaki_auto_pause(false), StoreError::none);
        QCOMPARE(settings.save_sasayaki_skip_controls(true), StoreError::none);
        const QJsonObject object = read_object(settings_file(dir));
        QVERIFY(object.value(QStringLiteral("enableSasayaki")).isBool());
        QCOMPARE(object.value(QStringLiteral("enableSasayaki")).toBool(), true);
        QVERIFY(object.value(QStringLiteral("sasayakiAutoScroll")).isBool());
        QCOMPARE(object.value(QStringLiteral("sasayakiAutoScroll")).toBool(), false);
        QVERIFY(object.value(QStringLiteral("sasayakiAutoPause")).isBool());
        QCOMPARE(object.value(QStringLiteral("sasayakiAutoPause")).toBool(), false);
        QVERIFY(object.value(QStringLiteral("sasayakiSkipControls")).isBool());
        QCOMPARE(object.value(QStringLiteral("sasayakiSkipControls")).toBool(), true);
        QCOMPARE(object.value(QStringLiteral("customCSS")).toString(), QStringLiteral("p{}"));
        const SasayakiSettings stored = settings.sasayaki_settings();
        QCOMPARE(stored.enable, true);
        QCOMPARE(stored.auto_scroll, false);
        QCOMPARE(stored.auto_pause, false);
        QCOMPARE(stored.skip_controls, true);
    }

    // Legacy migration covers the former single preferred source.
    void audio_preferences_defaults_and_legacy_migration() {
        using namespace niratan::dictionary;
        using niratan::settings::AudioSettings;
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = settings_file(dir);
        GlobalSettings settings(path);
        QCOMPARE(settings.audio_settings(),
                 (AudioSettings{{default_audio_source()}, false, false, "interrupt"}));
        QVERIFY(!std::filesystem::exists(path));
        const std::string fixture =
            "{\"preferredAudioSource\":\"http://127.0.0.1:5050/?term={term}&reading={reading}\"}";
        write_text(path, fixture);
        QCOMPARE(settings.audio_settings().sources,
                 (std::vector<AudioSource>{
                     {"Preferred", "http://127.0.0.1:5050/?term={term}&reading={reading}"},
                     default_audio_source()}));
        QCOMPARE(read_text(path), fixture);
        write_text(path,
                   "{\"preferredAudioSource\":\"https://hoshi-reader.manhhaoo-do.workers.dev/"
                   "?term={term}&reading={reading}\"}");
        QCOMPARE(settings.audio_settings().sources,
                 (std::vector<AudioSource>{default_audio_source()}));
        write_text(path, "{\"preferredAudioSource\":\"https://example.org/\"}");
        QCOMPARE(settings.audio_settings().sources,
                 (std::vector<AudioSource>{default_audio_source()}));
        write_text(path, "{\"preferredAudioSource\":true}");
        QCOMPARE(settings.audio_settings().sources,
                 (std::vector<AudioSource>{default_audio_source()}));
    }

    void audio_sources_decode_all_or_nothing() {
        using namespace niratan::dictionary;
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = settings_file(dir);
        GlobalSettings settings(path);
        for (const auto* value : {
                 "false",
                 "{}",
                 "[{\"name\":\"A\",\"url\":\"abc\",\"isEnabled\":true}]",
                 "[{\"name\":\"A\",\"url\":\"abc\",\"isEnabled\":true,\"isDefault\":false},"
                 "{\"name\":5}]",
             }) {
            write_text(
                path,
                std::string("{\"preferredAudioSource\":\"https://test/{term}\",\"audioSources\":") +
                    value + "}");
            QCOMPARE(settings.audio_settings().sources,
                     (std::vector<AudioSource>{default_audio_source()}));
        }
        write_text(
            path,
            R"({"audioSources":[{"name":"A","url":"abc","isEnabled":false,"isDefault":false,"id":"ignored"}]})");
        QCOMPARE(settings.audio_settings().sources,
                 (std::vector<AudioSource>{{"A", "abc", false}}));
        write_text(path, "{\"audioSources\":[],\"preferredAudioSource\":\"https://test/{term}\"}");
        QVERIFY(settings.audio_settings().sources.empty());
    }

    void audio_preferences_save_ordered_sources_and_playback() {
        using namespace niratan::dictionary;
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = settings_file(dir);
        write_text(path, R"({"customCSS":"p{}","audioPlaybackMode":"unknown"})");
        GlobalSettings settings(path);
        QCOMPARE(settings.audio_settings().playback_mode, std::string("interrupt"));
        const std::vector<AudioSource> sources{{"A", "abc", false}, default_audio_source()};
        QCOMPARE(settings.save_audio_sources(sources), StoreError::none);
        QCOMPARE(settings.audio_settings().sources, sources);
        const auto json = read_object(path).value("audioSources").toArray();
        QCOMPARE(json.size(), 2);
        QCOMPARE(json.at(0).toObject(),
                 (QJsonObject{
                     {"name", "A"}, {"url", "abc"}, {"isEnabled", false}, {"isDefault", false}}));
        QCOMPARE(settings.save_audio_autoplay(true), StoreError::none);
        QCOMPARE(settings.save_audio_playback_mode("duck"), StoreError::none);
        QVERIFY(settings.audio_settings().autoplay);
        QCOMPARE(settings.audio_settings().playback_mode, std::string("duck"));
        QCOMPARE(read_object(path).value("customCSS").toString(), QString("p{}"));
        const auto saved = read_text(path);
        settings.save_audio_playback_mode("unknown");
        QCOMPARE(read_text(path), saved);
    }

    void local_source_migrates_and_disables_without_reordering_other_sources() {
        using namespace niratan::dictionary;
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = settings_file(dir);
        const std::string fixture =
            "{\"enableLocalAudio\":true,\"audioSources\":["
            "{\"name\":\"First\",\"url\":\"first\",\"isEnabled\":true,\"isDefault\":false},"
            "{\"name\":\"Old\",\"url\":\"http://localhost:8765/localaudio/get/"
            "?term={term}&reading={reading}\",\"isEnabled\":false,\"isDefault\":false},"
            "{\"name\":\"Last\",\"url\":\"last\",\"isEnabled\":true,\"isDefault\":false}]}";
        write_text(path, fixture);
        GlobalSettings settings(path);
        auto local = local_audio_source();
        local.is_enabled = false;
        const AudioSource first{"First", "first"};
        const AudioSource last{"Last", "last"};
        QCOMPARE(settings.audio_settings().sources, (std::vector<AudioSource>{first, local, last}));
        QCOMPARE(read_text(path), fixture);
        QCOMPARE(settings.save_enable_local_audio(true), StoreError::none);
        QCOMPARE(settings.audio_settings().sources, (std::vector<AudioSource>{first, local, last}));
        QVERIFY(!read_text(path).contains("localhost:8765"));
        QCOMPARE(settings.save_enable_local_audio(false), StoreError::none);
        QVERIFY(!settings.audio_settings().enable_local_audio);
        QCOMPARE(settings.audio_settings().sources, (std::vector<AudioSource>{first, last}));
        QCOMPARE(read_object(path).value("audioSources").toArray().size(), 2);
        QCOMPARE(settings.save_enable_local_audio(true), StoreError::none);
        QVERIFY(settings.audio_settings().enable_local_audio);
        QCOMPARE(settings.audio_settings().sources,
                 (std::vector<AudioSource>{local_audio_source(), first, last}));
    }

    // A colour save writes the normalized value, not its input, and keeps
    // every other key.
    void saveSasayakiColors_writeNormalizedValues() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        write_text(settings_file(dir), R"({"customCSS":"p{}"})");
        GlobalSettings settings(settings_file(dir));
        QCOMPARE(settings.save_sasayaki_text_color("  #abc\n"), StoreError::none);
        QCOMPARE(settings.save_sasayaki_background_color("#112233FF"), StoreError::none);
        QCOMPARE(settings.save_sasayaki_dark_text_color("ffff"), StoreError::none);
        QCOMPARE(settings.save_sasayaki_dark_background_color("#00000000"), StoreError::none);
        const QJsonObject object = read_object(settings_file(dir));
        QCOMPARE(object.value(QStringLiteral("sasayakiTextColor")).toString(),
                 QStringLiteral("#AABBCC"));
        QCOMPARE(object.value(QStringLiteral("sasayakiBackgroundColor")).toString(),
                 QStringLiteral("#112233"));
        QCOMPARE(object.value(QStringLiteral("sasayakiDarkTextColor")).toString(),
                 QStringLiteral("#FFFFFF"));
        QCOMPARE(object.value(QStringLiteral("sasayakiDarkBackgroundColor")).toString(),
                 QStringLiteral("#00000000"));
        QCOMPARE(object.value(QStringLiteral("customCSS")).toString(), QStringLiteral("p{}"));
        QCOMPARE(settings.sasayaki_settings(),
                 (SasayakiSettings{false, true, true, false, "#AABBCC", "#112233", "#FFFFFF",
                                   "#00000000"}));
    }

    // An input that does not decode writes nothing and fails.
    void saveSasayakiColors_rejectUndecodableValues() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const std::string text = R"({"customCSS":"p{}"})";
        write_text(settings_file(dir), text);
        GlobalSettings settings(settings_file(dir));
        QCOMPARE(settings.save_sasayaki_text_color("nope"), StoreError::io_error);
        QCOMPARE(settings.save_sasayaki_background_color("#12345"), StoreError::io_error);
        QCOMPARE(settings.save_sasayaki_dark_text_color("#GGGGGG"), StoreError::io_error);
        QCOMPARE(settings.save_sasayaki_dark_background_color(""), StoreError::io_error);
        QCOMPARE(read_text(settings_file(dir)), text);

        QTemporaryDir empty;
        QVERIFY(empty.isValid());
        GlobalSettings fresh(settings_file(empty));
        QCOMPARE(fresh.save_sasayaki_text_color("#1234567"), StoreError::io_error);
        QVERIFY(!std::filesystem::exists(settings_file(empty)));
    }

    // interfaceAnimationSpeed (Linux only): stored values that do not read as a
    // number within 0.5..2 give 1, as the motion design says.
    void animationSpeed_readsStoredValues_data() {
        QTest::addColumn<QString>("document");
        QTest::addColumn<double>("expected");
        // No key.
        QTest::newRow("no key") << R"({"customCSS":"p{}"})" << 1.0;
        // Not a JSON number.
        QTest::newRow("string") << R"({"interfaceAnimationSpeed":"1.5"})" << 1.0;
        QTest::newRow("bool") << R"({"interfaceAnimationSpeed":true})" << 1.0;
        QTest::newRow("null") << R"({"interfaceAnimationSpeed":null})" << 1.0;
        QTest::newRow("array") << R"({"interfaceAnimationSpeed":[]})" << 1.0;
        QTest::newRow("object") << R"({"interfaceAnimationSpeed":{}})" << 1.0;
        // Outside 0.5..2 on the raw value, the ends inside.
        QTest::newRow("0.25") << R"({"interfaceAnimationSpeed":0.25})" << 1.0;
        QTest::newRow("0.49") << R"({"interfaceAnimationSpeed":0.49})" << 1.0;
        QTest::newRow("2.01") << R"({"interfaceAnimationSpeed":2.01})" << 1.0;
        QTest::newRow("3") << R"({"interfaceAnimationSpeed":3})" << 1.0;
        QTest::newRow("0") << R"({"interfaceAnimationSpeed":0})" << 1.0;
        QTest::newRow("-1") << R"({"interfaceAnimationSpeed":-1})" << 1.0;
        QTest::newRow("0.5") << R"({"interfaceAnimationSpeed":0.5})" << 0.5;
        QTest::newRow("2.0") << R"({"interfaceAnimationSpeed":2.0})" << 2.0;
        // Between steps snaps to the nearest, ties up.
        QTest::newRow("1.1") << R"({"interfaceAnimationSpeed":1.1})" << 1.0;
        QTest::newRow("1.2") << R"({"interfaceAnimationSpeed":1.2})" << 1.25;
        QTest::newRow("0.6") << R"({"interfaceAnimationSpeed":0.6})" << 0.5;
        QTest::newRow("1.9") << R"({"interfaceAnimationSpeed":1.9})" << 2.0;
        QTest::newRow("1.125") << R"({"interfaceAnimationSpeed":1.125})" << 1.25;
        QTest::newRow("integer 2") << R"({"interfaceAnimationSpeed":2})" << 2.0;
        // A damaged or non-object document.
        QTest::newRow("damaged") << "{bad json" << 1.0;
        QTest::newRow("array document") << "[1.5]" << 1.0;
    }

    void animationSpeed_readsStoredValues() {
        QFETCH(QString, document);
        QFETCH(double, expected);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = settings_file(dir);
        write_text(path, document.toStdString());
        QCOMPARE(GlobalSettings(path).interface_animation_speed(), expected);
        QCOMPARE(QString::fromStdString(read_text(path)), document);
    }

    // The save writes a JSON number and keeps every other key.
    void animationSpeed_saveWritesNumberAndKeepsOtherKeys() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = settings_file(dir);
        write_text(path, R"({"customCSS":"p{}","enableStatistics":true})");
        GlobalSettings settings(path);
        QCOMPARE(settings.save_interface_animation_speed(1.25), StoreError::none);
        const QJsonObject object = read_object(path);
        QVERIFY(object.value(QStringLiteral("interfaceAnimationSpeed")).isDouble());
        QCOMPARE(object.value(QStringLiteral("interfaceAnimationSpeed")).toDouble(), 1.25);
        QCOMPARE(object.value(QStringLiteral("customCSS")).toString(), QStringLiteral("p{}"));
        QCOMPARE(object.value(QStringLiteral("enableStatistics")).toBool(), true);
        QCOMPARE(object.size(), 3);
        QCOMPARE(settings.interface_animation_speed(), 1.25);
    }

    // The save snaps and clamps.
    void animationSpeed_saveSnapsAndClamps_data() {
        QTest::addColumn<double>("input");
        QTest::addColumn<double>("expected");
        QTest::newRow("1.3") << 1.3 << 1.25;
        QTest::newRow("5") << 5.0 << 2.0;
        QTest::newRow("0.1") << 0.1 << 0.5;
    }

    void animationSpeed_saveSnapsAndClamps() {
        QFETCH(double, input);
        QFETCH(double, expected);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = settings_file(dir);
        GlobalSettings settings(path);
        QCOMPARE(settings.save_interface_animation_speed(input), StoreError::none);
        QCOMPARE(read_object(path).value(QStringLiteral("interfaceAnimationSpeed")).toDouble(),
                 expected);
        QCOMPARE(settings.interface_animation_speed(), expected);
    }

    // A damaged document is never rewritten; a non-finite speed writes
    // nothing.
    void animationSpeed_saveRejectsDamageAndNonFinite() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = settings_file(dir);
        write_text(path, "{bad json");
        GlobalSettings settings(path);
        QCOMPARE(settings.save_interface_animation_speed(1.5), StoreError::io_error);
        QCOMPARE(read_text(path), std::string("{bad json"));

        const std::string text = R"({"interfaceAnimationSpeed":1.5})";
        write_text(path, text);
        QCOMPARE(settings.save_interface_animation_speed(std::numeric_limits<double>::quiet_NaN()),
                 StoreError::io_error);
        QCOMPARE(settings.save_interface_animation_speed(std::numeric_limits<double>::infinity()),
                 StoreError::io_error);
        QCOMPARE(read_text(path), text);
        QCOMPARE(settings.interface_animation_speed(), 1.5);

        QTemporaryDir empty;
        QVERIFY(empty.isValid());
        GlobalSettings fresh(settings_file(empty));
        QCOMPARE(fresh.save_interface_animation_speed(-std::numeric_limits<double>::infinity()),
                 StoreError::io_error);
        QVERIFY(!std::filesystem::exists(settings_file(empty)));
    }

    void interfaceColors_unreadableValuesGiveDefaults() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = settings_file(dir);
        const GlobalSettings settings(path);
        QCOMPARE(settings.interface_colors(), InterfaceColorPreferences{});
        QVERIFY(!settings.interface_wallpaper_color().has_value());

        write_text(path,
                   R"({"interfaceColorSource":"wallpaper","interfaceColorStyle":3,)"
                   R"("interfaceColorSeed":"blue","interfaceColorWallpaper":"none"})");
        QCOMPARE(settings.interface_colors(), InterfaceColorPreferences{});
        QVERIFY(!settings.interface_wallpaper_color().has_value());
    }

    // The preferences and the wallpaper's colour are saved apart and keep
    // every other key.
    void interfaceColors_saveKeepsOtherKeys() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = settings_file(dir);
        write_text(path, R"({"customCSS":"p{}"})");
        GlobalSettings settings(path);
        const InterfaceColorPreferences chosen{InterfaceColorSource::wallpaper,
                                               niratan::color::PaletteStyle::vivid,
                                               {0xD6, 0x88, 0x4F}};
        QCOMPARE(settings.save_interface_colors(chosen), StoreError::none);
        const niratan::color::Rgba blue{0x35, 0xA5, 0xFC};
        QCOMPARE(settings.save_interface_wallpaper_color(blue), StoreError::none);

        const QJsonObject object = read_object(path);
        QCOMPARE(object.value(QStringLiteral("interfaceColorSource")).toString(),
                 QStringLiteral("Wallpaper"));
        QCOMPARE(object.value(QStringLiteral("interfaceColorStyle")).toString(),
                 QStringLiteral("Vivid"));
        QCOMPARE(object.value(QStringLiteral("interfaceColorSeed")).toString(),
                 QStringLiteral("#D6884F"));
        QCOMPARE(object.value(QStringLiteral("customCSS")).toString(), QStringLiteral("p{}"));
        QCOMPARE(settings.interface_colors(), chosen);
        QCOMPARE(settings.interface_wallpaper_color(), std::optional(blue));

        QCOMPARE(settings.save_interface_wallpaper_color(std::nullopt), StoreError::none);
        QVERIFY(!settings.interface_wallpaper_color().has_value());
        QCOMPARE(settings.interface_colors(), chosen);
    }

    void interfaceGlass_readsAndKeepsOtherKeys() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = settings_file(dir);
        GlobalSettings settings(path);
        QCOMPARE(settings.interface_glass(), GlassPreferences{});

        write_text(path,
                   R"({"customCSS":"p{}","interfaceGlassStyle":"off",)"
                   R"("interfaceGlassTint":"0.2"})");
        QCOMPARE(settings.interface_glass(), GlassPreferences{});
        write_text(path, R"({"customCSS":"p{}","interfaceGlassTint":7})");
        QCOMPARE(settings.interface_glass(), (GlassPreferences{GlassStyle::glass, 1}));

        for (const auto style : {GlassStyle::off, GlassStyle::glass, GlassStyle::drop}) {
            const GlassPreferences chosen{style, 0.25};
            QCOMPARE(settings.save_interface_glass(chosen), StoreError::none);
            QCOMPARE(settings.interface_glass(), chosen);
        }
        const QJsonObject object = read_object(path);
        QCOMPARE(object.value(QStringLiteral("interfaceGlassStyle")).toString(),
                 QStringLiteral("Drop"));
        QCOMPARE(object.value(QStringLiteral("customCSS")).toString(), QStringLiteral("p{}"));
    }

    // An absent or unreadable size reads as none, and the maximised state on
    // its own.
    void mainWindow_readsAndKeepsOtherKeys() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = settings_file(dir);
        GlobalSettings settings(path);
        QCOMPARE(settings.main_window(), MainWindowState{});

        write_text(path,
                   R"({"customCSS":"p{}","mainWindowWidth":"wide",)"
                   R"("mainWindowHeight":700,"mainWindowMaximized":true})");
        QCOMPARE(settings.main_window(), (MainWindowState{0, 0, true}));

        const MainWindowState chosen{1280, 800, false};
        QCOMPARE(settings.save_main_window(chosen), StoreError::none);
        QCOMPARE(settings.main_window(), chosen);
        QCOMPARE(read_object(path).value(QStringLiteral("customCSS")).toString(),
                 QStringLiteral("p{}"));
    }
};

QTEST_APPLESS_MAIN(GlobalSettingsTest)
#include "tst_global_settings.moc"
