// SPDX-License-Identifier: GPL-3.0-or-later

#include "services/audio/recording_preference.h"
#include "services/profiles/profile_repository.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

#include <filesystem>
#include <optional>
#include <string>

using niratan::audio::RecordingPreferenceStore;
using niratan::dictionary::PreferredRecording;
using niratan::profiles::ContentLanguage;
using niratan::profiles::ProfileRepository;

namespace {

const std::string kSource = "http://127.0.0.1:5050/localaudio/get/?term={term}&reading={reading}";

std::filesystem::path root_of(const QTemporaryDir& directory) {
    return std::filesystem::path(directory.path().toStdString());
}

std::filesystem::path active_file(const std::filesystem::path& root) {
    const ProfileRepository repository(root);
    return *repository.profile_directory(repository.active_profile().id) / "word_audio.json";
}

void write_text(const std::filesystem::path& path, const QByteArray& text) {
    std::filesystem::create_directories(path.parent_path());
    QFile file(QString::fromStdString(path.string()));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(text);
}

QJsonObject read_object(const std::filesystem::path& path) {
    QFile file(QString::fromStdString(path.string()));
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object()
                                          : QJsonObject{};
}

}  // namespace

class RecordingPreferenceTest : public QObject {
    Q_OBJECT

   private slots:
    void a_missing_file_or_key_is_no_preference();
    void a_saved_preference_loads_and_keeps_other_keys();
    void forget_drops_only_the_preference();
    void each_profile_keeps_its_own_preference();
    void a_damaged_file_is_left_untouched();
};

void RecordingPreferenceTest::a_missing_file_or_key_is_no_preference() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const RecordingPreferenceStore store(root_of(directory));
    QCOMPARE(store.load(), std::nullopt);

    write_text(active_file(root_of(directory)), R"({"other": 1})");
    QCOMPARE(store.load(), std::nullopt);
    write_text(active_file(root_of(directory)), R"({"preferredRecording": {"source": "x"}})");
    QCOMPARE(store.load(), std::nullopt);
}

void RecordingPreferenceTest::a_saved_preference_loads_and_keeps_other_keys() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto file = active_file(root_of(directory));
    write_text(file, R"({"other": 1})");
    const RecordingPreferenceStore store(root_of(directory));

    QVERIFY(!store.save({"", "OALD10 US"}));
    // A recording without a name is remembered as the source's first one.
    QVERIFY(store.save({kSource, "  "}));
    QCOMPARE(store.load(), (std::optional<PreferredRecording>{{kSource, ""}}));
    QVERIFY(store.save({kSource, " OALD10 US "}));
    QCOMPARE(store.load(), (std::optional<PreferredRecording>{{kSource, "OALD10 US"}}));
    QCOMPARE(read_object(file).value("other").toInt(), 1);
    QVERIFY(store.save({kSource, "OALD10 UK"}));
    QCOMPARE(store.load(), (std::optional<PreferredRecording>{{kSource, "OALD10 UK"}}));
}

void RecordingPreferenceTest::forget_drops_only_the_preference() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const RecordingPreferenceStore store(root_of(directory));
    QVERIFY(store.forget());

    const auto file = active_file(root_of(directory));
    write_text(file, R"({"other": 1})");
    QVERIFY(store.save({kSource, "OALD10 US"}));
    QVERIFY(store.forget());
    QCOMPARE(store.load(), std::nullopt);
    QCOMPARE(read_object(file), (QJsonObject{{"other", 1}}));
}

void RecordingPreferenceTest::each_profile_keeps_its_own_preference() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto root = root_of(directory);
    const RecordingPreferenceStore store(root);
    QVERIFY(store.save({kSource, "OALD10 US"}));

    ProfileRepository repository(root);
    const std::string japanese = repository.active_profile().id;
    const auto english =
        repository.create_profile("English", ContentLanguage::english, std::nullopt);
    QVERIFY(english.profile.has_value());
    QVERIFY(!repository.set_active_profile(english.profile->id).has_value());
    QCOMPARE(store.load(), std::nullopt);
    QVERIFY(store.save({kSource, "OALD10 UK"}));

    QVERIFY(!repository.set_active_profile(japanese).has_value());
    QCOMPARE(store.load(), (std::optional<PreferredRecording>{{kSource, "OALD10 US"}}));
}

void RecordingPreferenceTest::a_damaged_file_is_left_untouched() {
    for (const QByteArray& contents : {QByteArray("{not json"), QByteArray("[]")}) {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto file = active_file(root_of(directory));
        write_text(file, contents);
        const RecordingPreferenceStore store(root_of(directory));

        QCOMPARE(store.load(), std::nullopt);
        QVERIFY(!store.save({kSource, "OALD10 US"}));
        QVERIFY(!store.forget());
        QFile damaged(QString::fromStdString(file.string()));
        QVERIFY(damaged.open(QIODevice::ReadOnly));
        QCOMPARE(damaged.readAll(), contents);
    }
}

QTEST_APPLESS_MAIN(RecordingPreferenceTest)
#include "tst_recording_preference.moc"
