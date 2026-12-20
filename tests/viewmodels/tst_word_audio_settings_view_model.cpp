// SPDX-License-Identifier: GPL-3.0-or-later

#include "viewmodels/settings/word_audio_settings_view_model.h"

#include <QFile>
#include <QSignalSpy>
#include <QTest>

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
        const QString path = root.path() + QStringLiteral("/fixture.db");
        const auto url = QUrl::fromLocalFile(path);
        const QString target =
            QString::fromStdString((niratan::storage::data_root() / "Audio/android.db").string());
        WordAudioSettingsViewModel model;
        model.refreshDatabaseSize();
        QVERIFY(model.audioDatabaseSize().isEmpty());
        for (const QByteArray& contents : {QByteArray(10, 'a'), QByteArray(2048, 'b')}) {
            QFile fixture(path);
            QVERIFY(fixture.open(QIODevice::WriteOnly));
            QCOMPARE(fixture.write(contents), contents.size());
            fixture.close();
            model.importAudioDatabase(url);
            QVERIFY(!model.audioDatabaseSize().isEmpty());
            QFile copy(target);
            QVERIFY(copy.open(QIODevice::ReadOnly));
            QCOMPARE(copy.readAll(), contents);
        }
        const auto size = model.audioDatabaseSize();
        model.importAudioDatabase(QUrl::fromLocalFile(path + QStringLiteral(".missing.db")));
        QCOMPARE(model.audioDatabaseSize(), size);
        QVERIFY(!QFile::exists(target));
        model.importAudioDatabase(url);
        QVERIFY(QFile::exists(target));
        model.deleteAudioDatabase();
        QVERIFY(!QFile::exists(target));
        QVERIFY(model.audioDatabaseSize().isEmpty());
        model.deleteAudioDatabase();
        QVERIFY(model.audioDatabaseSize().isEmpty());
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
