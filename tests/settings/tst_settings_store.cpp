// SPDX-License-Identifier: GPL-3.0-or-later

#include "services/settings/settings_store.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QTemporaryDir>
#include <QTest>

#include <filesystem>
#include <fstream>
#include <string>

#include "models/profiles/dictionary_settings.h"
#include "models/profiles/reader_settings.h"
#include "services/profiles/profile_repository.h"

using niratan::profiles::default_dictionary_settings;
using niratan::profiles::default_reader_settings;
using niratan::settings::SettingsStore;
using niratan::settings::StoreError;
using ReaderProfileSettings = niratan::profiles::ReaderProfileSettings;
using DictionaryProfileSettings = niratan::profiles::DictionaryProfileSettings;

namespace {

std::filesystem::path make_root(const QTemporaryDir& dir) {
    return std::filesystem::path(dir.path().toStdString());
}

void write_text(const std::filesystem::path& path, const std::string& text) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f << text;
}

}  // namespace

class SettingsStoreTest : public QObject {
    Q_OBJECT

   private slots:
    // --- profile settings save ---

    void saveReader_unsafeProfileId_returnsError() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsStore store(make_root(dir));

        const auto err = store.save_reader("../escape", default_reader_settings());
        QCOMPARE(err, StoreError::unsafe_profile_id);
    }

    // --- dictionary_settings_for ---

    void dictionarySettingsFor_missingFile_returnsFallback() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsStore store(make_root(dir));

        DictionaryProfileSettings fallback = default_dictionary_settings();
        fallback.max_results = 5;

        const auto result = store.dictionary_settings_for("profile-other", fallback);
        QCOMPARE(result.max_results, 5);
    }

    void dictionarySettingsFor_existingFile_returnsStoredSettings() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto root = make_root(dir);
        std::filesystem::create_directories(root / "Profiles" / "profile-other");
        SettingsStore store(root);

        DictionaryProfileSettings s = default_dictionary_settings();
        s.max_results = 12;
        store.save_dictionary("profile-other", s);

        const auto fallback = default_dictionary_settings();
        const auto result = store.dictionary_settings_for("profile-other", fallback);
        QCOMPARE(result.max_results, 12);
    }

    // --- active profile (the initial index is written on first use) ---

    void activeReader_missingFile_returnsDefaults() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsStore store(make_root(dir));

        const auto result = store.active_reader();
        QCOMPARE(result.status, niratan::settings::LoadStatus::missing);
        QCOMPARE(result.settings.font_size, niratan::profiles::default_reader_settings().font_size);
    }

    void activeReader_damagedFile_isInvalidWithDefaults() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto root = make_root(dir);
        SettingsStore store(root);
        write_text(root / "Profiles" / std::string(store.active_profile_id()) /
                       "reader_settings.json",
                   "{bad json");

        const auto result = store.active_reader();
        QCOMPARE(result.status, niratan::settings::LoadStatus::invalid);
        QVERIFY(!result.error.empty());
        QCOMPARE(result.settings.font_size, niratan::profiles::default_reader_settings().font_size);
    }

    void activeReader_savedFile_roundTrips() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsStore store(make_root(dir));

        ReaderProfileSettings s = default_reader_settings();
        s.font_size = 30;
        const auto err = store.save_active_reader(s);
        QCOMPARE(err, StoreError::none);

        const auto result = store.active_reader();
        QCOMPARE(result.status, niratan::settings::LoadStatus::success);
        QCOMPARE(result.settings.font_size, 30);
    }

    void activeDictionary_savedFile_roundTrips() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsStore store(make_root(dir));

        DictionaryProfileSettings s = default_dictionary_settings();
        s.max_results = 10;
        const auto err = store.save_active_dictionary(s);
        QCOMPARE(err, StoreError::none);

        const auto result = store.active_dictionary();
        QCOMPARE(result.status, niratan::settings::LoadStatus::success);
        QCOMPARE(result.settings.max_results, 10);
    }

    // --- active profile follows the index (activate) ---

    void activeProfileId_followsASwitch() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto root = make_root(dir);
        SettingsStore store(root);
        niratan::profiles::ProfileRepository repository(root);
        const auto created = repository.create_profile(
            "English", niratan::profiles::ContentLanguage::english, std::nullopt);
        QVERIFY(created.profile.has_value());
        QVERIFY(!repository.set_active_profile(created.profile->id).has_value());

        QCOMPARE(store.active_profile_id(), created.profile->id);

        ReaderProfileSettings s = default_reader_settings();
        s.font_size = 27;
        QCOMPARE(store.save_active_reader(s), StoreError::none);
        QCOMPARE(store.load_reader(created.profile->id)->font_size, 27);
        QVERIFY(!store.load_reader("default-ja").has_value());
    }

    // --- update_active_reader (one edit) ---

    void updateActiveReader_keepsFieldsWrittenElsewhere() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto root = make_root(dir);
        SettingsStore store(root);
        SettingsStore other(root);

        ReaderProfileSettings stale = default_reader_settings();
        QCOMPARE(store.save_active_reader(stale), StoreError::none);
        ReaderProfileSettings changed = stale;
        changed.show_sasayaki_toggle = !stale.show_sasayaki_toggle;
        QCOMPARE(other.save_active_reader(changed), StoreError::none);

        QCOMPARE(store.update_active_reader([](ReaderProfileSettings& r) { r.font_size = 33; }),
                 StoreError::none);

        const auto result = store.active_reader();
        QCOMPARE(result.settings.font_size, 33);
        QCOMPARE(result.settings.show_sasayaki_toggle, changed.show_sasayaki_toggle);
    }

    void updateActiveReader_damagedFile_isLeftUntouched() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto root = make_root(dir);
        SettingsStore store(root);
        const auto path = root / "Profiles" / store.active_profile_id() / "reader_settings.json";
        write_text(path, "{bad json");

        QCOMPARE(store.update_active_reader([](ReaderProfileSettings& r) { r.font_size = 33; }),
                 StoreError::io_error);

        std::ifstream f(path, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(f)),
                               std::istreambuf_iterator<char>());
        QCOMPARE(text, std::string("{bad json"));
    }

    // --- refresh notifies the other consumers ---

    void refresh_runsSubscribedListenersUntilUnsubscribed() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        SettingsStore store(make_root(dir));
        int first = 0;
        int second = 0;
        const auto token = store.subscribe([&first] { ++first; });
        store.subscribe([&second] { ++second; });

        store.refresh();
        QCOMPARE(first, 1);
        QCOMPARE(second, 1);

        store.unsubscribe(token);
        store.refresh();
        QCOMPARE(first, 1);
        QCOMPARE(second, 2);
    }
};

QTEST_APPLESS_MAIN(SettingsStoreTest)
#include "tst_settings_store.moc"
