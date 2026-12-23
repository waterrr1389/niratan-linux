// SPDX-License-Identifier: GPL-3.0-or-later

#include "viewmodels/settings/word_audio_settings_view_model.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSignalSpy>
#include <QTest>

#include <memory>

#include "../audio/android_db_fixture.h"
#include "data_root.h"
#include "models/dictionary/audio_source.h"
#include "services/audio/recording_preference.h"
#include "services/settings/global_settings.h"
#include "services/storage/app_roots.h"

using niratan::dictionary::default_audio_source;
using niratan::dictionary::local_audio_source;
using niratan::settings::GlobalSettings;
using niratan::settings::StoreError;
using niratan::test::TempDataRoot;
using niratan::viewmodels::WordAudioSettingsViewModel;

namespace {

QString database_path() {
    return QString::fromStdString((niratan::storage::data_root() / "Audio/android.db").string());
}

QByteArray contents(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

std::unique_ptr<niratan::test::AndroidDatabase> word_audio_database(int recordings) {
    auto database = std::make_unique<niratan::test::AndroidDatabase>();
    database->execute("CREATE TABLE android (source TEXT, file TEXT, data BLOB)");
    for (int index = 0; index < recordings; ++index) {
        database->add_entry("猫", "ねこ", "jpod", "cat.mp3");
        database->execute("INSERT INTO android VALUES ('jpod', 'cat.mp3', zeroblob(1000))");
    }
    return database;
}

void import_and_wait(WordAudioSettingsViewModel& model, const QString& file) {
    model.importAudioDatabase(QUrl::fromLocalFile(file));
    QTRY_VERIFY(!model.property("importingAudioDatabase").toBool());
}

}  // namespace

class WordAudioSettingsTest : public QObject {
    Q_OBJECT

   private slots:
    void add_trims_fields_and_refuses_only_blank_or_duplicate() {
        TempDataRoot root;
        QVERIFY(root.isValid());
        WordAudioSettingsViewModel model;
        QSignalSpy changes(&model, &WordAudioSettingsViewModel::audioSourcesChanged);
        QVERIFY(!model.addSource(QStringLiteral("\u3000"), QStringLiteral("template")));
        QVERIFY(!model.addSource(QStringLiteral("Name"), QStringLiteral("\t ")));
        QVERIFY(
            model.addSource(QStringLiteral("\u3000録音 \n"), QStringLiteral(" bare-template ")));
        QVERIFY(!model.addSource(QStringLiteral("Other"), QStringLiteral("bare-template")));
        QCOMPARE(changes.count(), 1);
        const auto sources = GlobalSettings::at_data_root().audio_settings().sources;
        QCOMPARE(sources,
                 (std::vector<niratan::dictionary::AudioSource>{
                     default_audio_source(), {"録音", "bare-template", true, false}}));
    }

    void row_edits_keep_order_and_protect_builtin_sources() {
        TempDataRoot root;
        QVERIFY(root.isValid());
        auto store = GlobalSettings::at_data_root();
        auto local = local_audio_source();
        const auto builtin = default_audio_source();
        QCOMPARE(store.save_enable_local_audio(true), StoreError::none);
        QCOMPARE(store.save_audio_sources({local, builtin, {"One", "one"}, {"Two", "two"}}),
                 StoreError::none);
        WordAudioSettingsViewModel model;
        model.moveSource(QStringLiteral("one"), QStringLiteral("two"));
        model.setSourceEnabled(QString::fromStdString(local.url), false);
        local.is_enabled = false;
        model.removeSource(QString::fromStdString(local.url));
        model.removeSource(QString::fromStdString(builtin.url));
        QCOMPARE(store.audio_settings().sources,
                 (std::vector<niratan::dictionary::AudioSource>{
                     local, builtin, {"Two", "two"}, {"One", "one"}}));
        model.moveSource(QStringLiteral("one"), QString::fromStdString(builtin.url));
        model.moveSource(QStringLiteral("one"), QStringLiteral("one"));
        QCOMPARE(store.audio_settings().sources,
                 (std::vector<niratan::dictionary::AudioSource>{
                     local, {"One", "one"}, builtin, {"Two", "two"}}));
        model.removeSource(QStringLiteral("one"));
        QCOMPARE(store.audio_settings().sources,
                 (std::vector<niratan::dictionary::AudioSource>{local, builtin, {"Two", "two"}}));
    }

    void imports_replaces_and_deletes_the_database() {
        TempDataRoot root;
        QVERIFY(root.isValid());
        WordAudioSettingsViewModel model;
        QVERIFY(model.audioDatabaseSize().isEmpty());
        for (const int recordings : {1, 200}) {
            const auto fixture = word_audio_database(recordings);
            import_and_wait(model, QString::fromStdString(fixture->path));
            QVERIFY(!model.audioDatabaseSize().isEmpty());
            QCOMPARE(contents(database_path()), contents(QString::fromStdString(fixture->path)));
        }
        model.deleteAudioDatabase();
        QVERIFY(!QFile::exists(database_path()));
        QVERIFY(model.audioDatabaseSize().isEmpty());
        model.deleteAudioDatabase();
        QVERIFY(model.audioDatabaseSize().isEmpty());
    }

    // A file that is gone, one cut short and one of another kind all leave the
    // database in use as it was, with a reason and nothing left beside it.
    void a_failed_import_keeps_the_old_database() {
        TempDataRoot root;
        QVERIFY(root.isValid());
        const auto fixture = word_audio_database(200);
        const QString source = QString::fromStdString(fixture->path);
        WordAudioSettingsViewModel model;
        import_and_wait(model, source);
        const QByteArray before = contents(database_path());
        QVERIFY(!before.isEmpty());

        const QString cut_short = root.path() + QStringLiteral("/short.db");
        QVERIFY(QFile::copy(source, cut_short));
        QVERIFY(QFile::resize(cut_short, before.size() / 2));
        const niratan::test::AndroidDatabase without_recordings;
        for (const QString& file : {root.path() + QStringLiteral("/missing.db"), cut_short,
                                    QString::fromStdString(without_recordings.path)}) {
            import_and_wait(model, file);
            QCOMPARE(contents(database_path()), before);
            QVERIFY(!model.property("audioDatabaseError").toString().isEmpty());
            QCOMPARE(QFileInfo(database_path()).dir().entryList(QDir::Files | QDir::Hidden),
                     QStringList{QStringLiteral("android.db")});
        }
    }

    // A source's first recording is named by the source, which follows a
    // rename of the list; a source no longer listed shows its URL.
    void a_first_recording_preference_names_its_source() {
        TempDataRoot root;
        QVERIFY(root.isValid());
        auto store = GlobalSettings::at_data_root();
        QCOMPARE(store.save_audio_sources({default_audio_source(), {"Anki", "anki-template"}}),
                 StoreError::none);
        const auto recordings = niratan::audio::RecordingPreferenceStore::at_data_root();
        QVERIFY(recordings);
        QVERIFY(recordings->save({"anki-template", ""}));
        WordAudioSettingsViewModel model;
        QCOMPARE(model.preferredRecording(), QStringLiteral("Anki (First Recording)"));
        QSignalSpy changes(&model, &WordAudioSettingsViewModel::preferredRecordingChanged);
        model.removeSource(QStringLiteral("anki-template"));
        QCOMPARE(changes.count(), 1);
        QCOMPARE(model.preferredRecording(), QStringLiteral("anki-template (First Recording)"));
        model.forgetPreferredRecording();
        QVERIFY(model.preferredRecording().isEmpty());
        QCOMPARE(recordings->load(), std::nullopt);
    }
};

QTEST_GUILESS_MAIN(WordAudioSettingsTest)
#include "tst_word_audio_settings_view_model.moc"
