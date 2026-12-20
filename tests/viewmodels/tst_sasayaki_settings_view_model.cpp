// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Sasayaki panel's settings bridge and the app-level Enable and Show Skip
// switches. Each test runs in a temporary data root so the active profile and both
// settings documents are real files.

#include "viewmodels/sasayaki/sasayaki_settings_view_model.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "data_root.h"
#include "services/profiles/profile_repository.h"
#include "services/settings/global_settings.h"
#include "services/settings/settings_store.h"
#include "services/storage/app_paths.h"
#include "../support/file_io.h"

using niratan::settings::GlobalSettings;
using niratan::settings::SettingsStore;
using niratan::settings::StoreError;
using niratan::test::TempDataRoot;
using niratan::viewmodels::SasayakiSettingsViewModel;

namespace {

std::filesystem::path settings_file() {
    return niratan::storage::data_root() / "settings.json";
}

std::filesystem::path reader_settings_file() {
    const niratan::profiles::ProfileRepository repository(niratan::storage::data_root());
    const auto directory = repository.profile_directory(repository.active_profile().id);
    return directory.has_value() ? *directory / "reader_settings.json" : std::filesystem::path{};
}

using niratan::test::read_object;
using niratan::test::read_text;
using niratan::test::write_text;

QStringList sorted_keys(const QJsonObject& object) {
    QStringList keys = object.keys();
    keys.sort();
    return keys;
}

}  // namespace

class SasayakiSettingsViewModelTest : public QObject {
    Q_OBJECT

   private slots:
    void settersWriteTheirOwnKeys();
    void toggleFollowsTheActiveProfileAndPreferencesStayGlobal();
    void failedSaveLeavesValueAndBytesAlone();
};

// Every setter writes exactly its own key and exposes the stored value,
// with colours normalized; the show toggle goes to the profile's reader
// settings, not the global document.
void SasayakiSettingsViewModelTest::settersWriteTheirOwnKeys() {
    TempDataRoot data;
    QVERIFY(data.isValid());
    SasayakiSettingsViewModel model;

    model.setAutoScroll(false);
    QCOMPARE(model.auto_scroll(), false);
    QCOMPARE(sorted_keys(read_object(settings_file())),
             QStringList{QStringLiteral("sasayakiAutoScroll")});

    model.setAutoPause(false);
    QCOMPARE(model.auto_pause(), false);
    QCOMPARE(
        sorted_keys(read_object(settings_file())),
        (QStringList{QStringLiteral("sasayakiAutoPause"), QStringLiteral("sasayakiAutoScroll")}));

    model.setTextColor(QStringLiteral("#abc"));
    QCOMPARE(model.text_color(), QStringLiteral("#AABBCC"));
    model.setBackgroundColor(QStringLiteral("#112233FF"));
    QCOMPARE(model.background_color(), QStringLiteral("#112233"));
    model.setDarkTextColor(QStringLiteral("ffff"));
    QCOMPARE(model.dark_text_color(), QStringLiteral("#FFFFFF"));
    model.setDarkBackgroundColor(QStringLiteral("#11223344"));
    QCOMPARE(model.dark_background_color(), QStringLiteral("#11223344"));

    const QJsonObject global = read_object(settings_file());
    QCOMPARE(sorted_keys(global),
             (QStringList{QStringLiteral("sasayakiAutoPause"), QStringLiteral("sasayakiAutoScroll"),
                          QStringLiteral("sasayakiBackgroundColor"),
                          QStringLiteral("sasayakiDarkBackgroundColor"),
                          QStringLiteral("sasayakiDarkTextColor"),
                          QStringLiteral("sasayakiTextColor")}));
    QCOMPARE(global.value(QStringLiteral("sasayakiAutoScroll")).toBool(), false);
    QCOMPARE(global.value(QStringLiteral("sasayakiAutoPause")).toBool(), false);
    QCOMPARE(global.value(QStringLiteral("sasayakiTextColor")).toString(),
             QStringLiteral("#AABBCC"));
    QCOMPARE(global.value(QStringLiteral("sasayakiBackgroundColor")).toString(),
             QStringLiteral("#112233"));
    QCOMPARE(global.value(QStringLiteral("sasayakiDarkTextColor")).toString(),
             QStringLiteral("#FFFFFF"));
    QCOMPARE(global.value(QStringLiteral("sasayakiDarkBackgroundColor")).toString(),
             QStringLiteral("#11223344"));
    QVERIFY(!global.contains(QStringLiteral("showSasayakiToggle")));

    model.setShowSasayakiToggle(true);
    QCOMPARE(model.show_sasayaki_toggle(), true);
    const QJsonObject reader = read_object(reader_settings_file());
    QCOMPARE(reader.value(QStringLiteral("showSasayakiToggle")).toBool(), true);
    QVERIFY(!read_object(settings_file()).contains(QStringLiteral("showSasayakiToggle")));
}

// A failed save leaves the exposed value and the bytes unchanged.
void SasayakiSettingsViewModelTest::failedSaveLeavesValueAndBytesAlone() {
    TempDataRoot data;
    QVERIFY(data.isValid());
    const std::filesystem::path global_path = settings_file();
    const std::filesystem::path reader_path = reader_settings_file();
    std::filesystem::create_directories(global_path.parent_path());
    std::filesystem::create_directories(reader_path.parent_path());
    write_text(global_path, "{bad json");
    write_text(reader_path, "{bad reader");

    SasayakiSettingsViewModel model;
    QCOMPARE(model.auto_scroll(), true);
    QCOMPARE(model.text_color(), QStringLiteral("#000000"));
    QCOMPARE(model.show_sasayaki_toggle(), false);

    model.setAutoScroll(false);
    model.setTextColor(QStringLiteral("#abc"));
    model.setShowSasayakiToggle(true);
    QCOMPARE(model.auto_scroll(), true);
    QCOMPARE(model.text_color(), QStringLiteral("#000000"));
    QCOMPARE(model.show_sasayaki_toggle(), false);
    QCOMPARE(read_text(global_path), std::string("{bad json"));
    QCOMPARE(read_text(reader_path), std::string("{bad reader"));
}

// The reader's Sasayaki toggle is profile-owned; the other Sasayaki preferences
// stay in the global settings document. After a profile switch the toggle lands in
// the active profile's reader_settings.json, keeping that file's other fields.
void SasayakiSettingsViewModelTest::toggleFollowsTheActiveProfileAndPreferencesStayGlobal() {
    TempDataRoot data;
    QVERIFY(data.isValid());
    std::string second_id;
    {
        niratan::profiles::ProfileRepository repository(niratan::storage::data_root());
        const auto created = repository.create_profile(
            "English", niratan::profiles::ContentLanguage::english, std::nullopt);
        QVERIFY(created.profile.has_value());
        second_id = created.profile->id;
    }
    SettingsStore seed(niratan::storage::data_root());
    auto second = niratan::profiles::default_reader_settings();
    second.font_size = 26;
    QCOMPARE(seed.save_reader(second_id, second), StoreError::none);

    SasayakiSettingsViewModel model;
    {
        niratan::profiles::ProfileRepository repository(niratan::storage::data_root());
        QVERIFY(!repository.set_active_profile(second_id).has_value());
    }

    model.setShowSasayakiToggle(true);
    model.setAutoScroll(false);

    const auto stored = seed.load_reader(second_id);
    QVERIFY(stored.has_value());
    QCOMPARE(stored->show_sasayaki_toggle, true);
    QCOMPARE(stored->font_size, 26);
    const auto first = seed.load_reader("default-ja");
    QVERIFY(!first.has_value() || !first->show_sasayaki_toggle);
    QCOMPARE(GlobalSettings(settings_file()).sasayaki_settings().auto_scroll, false);
}

QTEST_APPLESS_MAIN(SasayakiSettingsViewModelTest)
#include "tst_sasayaki_settings_view_model.moc"
