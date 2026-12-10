// SPDX-License-Identifier: GPL-3.0-or-later
// SyncView.swift, NativeReaderView.configure and BookshelfViewModel.syncBook.

#include "fakes/oauth_fixture.h"
#include "fakes/ttu_fixture.h"
#include "services/settings/global_settings.h"
#include "services/sync/oauth_credentials.h"
#include "viewmodels/sync/sync_settings_view_model.h"

#include <QJsonDocument>
#include <QSignalSpy>
#include <QTest>

#include <algorithm>

using namespace niratan;
using viewmodels::SyncSettingsViewModel;

namespace {

SyncSettingsViewModel::Config config(oauth_fixture::AuthFixture& fixture) {
    return {fixture.settings().parent_path().string(), fixture.config(),
            fixture.endpoint.base_url(), QTimeZone::utc()};
}

bool authorize(oauth_fixture::AuthFixture& fixture) {
    return sync::CredentialsStore(fixture.credentials())
        .save({"access", "refresh", oauth_fixture::client_id, {}});
}

bool authorize_library(oauth_fixture::AuthFixture& fixture, const ttu_fixture::Library& library,
                       SyncSettingsViewModel::Config& options) {
    const auto root = library.storage.app_directory();
    options.data_root = root.string();
    return oauth_fixture::write(root / "settings.json", oauth_fixture::read(fixture.settings())) &&
        sync::CredentialsStore(root / "sync/credentials.json")
            .save({"access", "refresh", oauth_fixture::client_id, {}});
}

// A book whose two sides both left the baseline: this device read to 600 of
// 1000 characters at remote_ms + 3000, Drive holds 250 at remote_ms, and both
// last agreed at remote_ms - 10000 (ttu_baseline.h's file format).
struct ConflictSetup {
    oauth_fixture::AuthFixture fixture;
    ttu_fixture::Library library;
    std::unique_ptr<SyncSettingsViewModel> model;
    QString folder;

    bool start() {
        if (!fixture.start() || !library.start() ||
            !library.bookmark(600, ttu_fixture::remote_ms + 3000)) {
            return false;
        }
        const QJsonObject baseline{{"localModified", qint64{ttu_fixture::remote_ms - 10000}},
                                   {"remoteModified", qint64{ttu_fixture::remote_ms - 10000}}};
        if (!ttu_fixture::write(library.path() / "ttu_sync_baseline.json",
                                QJsonDocument(baseline).toJson())) {
            return false;
        }
        auto options = config(fixture);
        if (!authorize_library(fixture, library, options)) {
            return false;
        }
        fixture.endpoint.enable_tree();
        ttu_fixture::seed_folders(fixture.endpoint);
        ttu_fixture::seed_media(fixture.endpoint);
        model = std::make_unique<SyncSettingsViewModel>(std::move(options));
        model->setEnabled(true);
        model->setAutoSync(true);
        folder = QString::fromStdString(library.book.folder);
        return model->auto_sync_enabled();
    }

    qsizetype uploads() const {
        return std::ranges::count_if(fixture.endpoint.requests(), [](const auto& request) {
            return request.path.startsWith(QStringLiteral("/upload/"));
        });
    }

    std::optional<books::Bookmark> bookmark() const {
        return library.storage.load_bookmark(library.book.folder);
    }

    static books::Bookmark local() {
        return {1, 0.125, 600,
                (ttu_fixture::remote_ms + 3000) / 1000.0 - ttu_fixture::unix_reference};
    }

    // Runs the bookshelf Sync entry to a pending conflict.
    bool conflict_from_bookshelf() {
        model->syncBook(folder);
        return QTest::qWaitFor([&] { return !model->syncing(); }, 5000) && model->hasConflict();
    }
};

}  // namespace

class SyncSettingsViewModelTest : public QObject {
    Q_OBJECT

   private slots:
    void qml_uses_the_process_instance() {
        // QML builds a default-constructible singleton itself and skips create(),
        // which would leave the page without the browser opener main() installs.
        QVERIFY(!std::is_default_constructible_v<SyncSettingsViewModel>);
    }

    void preferences_and_options() {
        oauth_fixture::AuthFixture fixture;
        QVERIFY(fixture.start());
        QVERIFY(oauth_fixture::write(
            fixture.settings(),
            R"({"enableStatistics":true,"enableSasayaki":true,"syncProvider":"gdrive","statisticsSyncMode":"Replace"})"));
        SyncSettingsViewModel model(config(fixture));
        QSignalSpy mode(&model, &SyncSettingsViewModel::syncModeChanged);
        model.setSyncMode("Manual");
        QCOMPARE(model.syncMode(), QStringLiteral("Manual"));
        QCOMPARE(mode.size(), 1);
        model.setAutoSync(true);
        QVERIFY(!model.auto_sync_enabled());
        model.setEnabled(true);
        // B1: an explicit Google Drive provider never auto-syncs a reader.
        QVERIFY(!model.auto_sync_enabled());
        QVERIFY(model.statisticsEnabled() && model.sasayakiEnabled());
        model.setSyncStatistics(true);
        model.setSyncAudioBook(true);
        const auto options = model.ttu_options(true);
        QVERIFY(options.sync_book_data && options.sync_stats && options.sync_audio_book &&
                options.import_only);
        QCOMPARE(options.stats_mode, statistics::StatisticsSyncMode::replace);
        model.setUploadBooks(false);
        QVERIFY(!model.ttu_options(false).sync_book_data);
        model.setEnabled(false);
        QVERIFY(!model.ttu_options(false).sync_stats);
        QVERIFY(model.ttu_options(false).sync_audio_book);
        SyncSettingsViewModel reopened(config(fixture));
        QCOMPARE(reopened.syncMode(), QStringLiteral("Manual"));
        QVERIFY(reopened.autoSync() && reopened.syncStatistics() && reopened.syncAudioBook());
        QVERIFY(!reopened.enabled() && !reopened.uploadBooks());
    }

    // B1: auto sync needs sync on, Auto Sync on and the ttu provider; an
    // explicit Google Drive provider never auto-syncs.
    void auto_sync_requires_ttu() {
        oauth_fixture::AuthFixture fixture;
        QVERIFY(fixture.start());
        QVERIFY(oauth_fixture::write(fixture.settings(),
                                     R"({"syncProvider":"gdrive","enableAutoSync":true})"));
        SyncSettingsViewModel gdrive(config(fixture));
        gdrive.setEnabled(true);
        QVERIFY(gdrive.autoSync());
        QVERIFY(!gdrive.auto_sync_enabled());

        QVERIFY(oauth_fixture::write(fixture.settings(),
                                     R"({"syncProvider":"ttu","enableAutoSync":true})"));
        SyncSettingsViewModel ttu(config(fixture));
        ttu.setEnabled(true);
        QVERIFY(ttu.auto_sync_enabled());
        ttu.setAutoSync(false);
        QVERIFY(!ttu.auto_sync_enabled());
        ttu.setAutoSync(true);
        ttu.setEnabled(false);
        QVERIFY(!ttu.auto_sync_enabled());
    }

    // B5: StatisticsSyncMode's raw value is read as Merge for a missing or
    // unknown value, written immediately and passed to ttu_options.
    void statistics_sync_mode_persists() {
        using enum statistics::StatisticsSyncMode;
        oauth_fixture::AuthFixture fixture;
        QVERIFY(fixture.start());
        QVERIFY(oauth_fixture::write(fixture.settings(), "{}"));
        SyncSettingsViewModel model(config(fixture));
        QCOMPARE(model.statisticsSyncMode(), QStringLiteral("Merge"));
        QCOMPARE(model.ttu_options(false).stats_mode, merge);
        QSignalSpy changed(&model, &SyncSettingsViewModel::statisticsSyncModeChanged);
        model.setStatisticsSyncMode(QStringLiteral("Replace"));
        QCOMPARE(model.statisticsSyncMode(), QStringLiteral("Replace"));
        QCOMPARE(changed.size(), 1);
        QCOMPARE(model.ttu_options(false).stats_mode, replace);
        QCOMPARE(QJsonDocument::fromJson(oauth_fixture::read(fixture.settings()))
                     .object()
                     .value("statisticsSyncMode")
                     .toString(),
                 QStringLiteral("Replace"));
        SyncSettingsViewModel reopened(config(fixture));
        QCOMPARE(reopened.statisticsSyncMode(), QStringLiteral("Replace"));
        QCOMPARE(reopened.ttu_options(true).stats_mode, replace);
        QVERIFY(oauth_fixture::write(fixture.settings(), R"({"statisticsSyncMode":"Sideways"})"));
        SyncSettingsViewModel unknown(config(fixture));
        QCOMPARE(unknown.statisticsSyncMode(), QStringLiteral("Merge"));
    }

    void write_failure_keeps_property() {
        oauth_fixture::AuthFixture fixture;
        QVERIFY(fixture.start());
        SyncSettingsViewModel model(config(fixture));
        QVERIFY(oauth_fixture::write(fixture.settings(), "{damaged"));
        QSignalSpy changed(&model, &SyncSettingsViewModel::enabledChanged);
        model.setEnabled(true);
        QVERIFY(!model.enabled());
        QVERIFY(!model.error().isEmpty());
        QCOMPARE(changed.size(), 0);
        QCOMPARE(oauth_fixture::read(fixture.settings()), "{damaged");
    }

    void authentication_tracks_client_id() {
        oauth_fixture::AuthFixture fixture;
        QVERIFY(fixture.start());
        QVERIFY(authorize(fixture));
        SyncSettingsViewModel model(config(fixture));
        QVERIFY(model.authenticated());
        QCOMPARE(model.connectionStatus(), QStringLiteral("Connected"));
        QSignalSpy changed(&model, &SyncSettingsViewModel::authenticatedChanged);
        model.setClientId("456-other.apps.googleusercontent.com");
        QVERIFY(!model.authenticated());
        QCOMPARE(model.connectionStatus(), QStringLiteral("Not connected"));
        QCOMPARE(changed.size(), 1);
        model.setClientId(" invalid ");
        model.signIn();
        QCOMPARE(model.error(), QStringLiteral("Invalid Client ID format"));
        QCOMPARE(fixture.browser_calls, 0);
        QVERIFY(fixture.endpoint.requests().empty());
    }

    void sign_in_cancel_exchange_and_sign_out() {
        oauth_fixture::AuthFixture fixture;
        QVERIFY(fixture.start());
        QVERIFY(authorize(fixture));
        SyncSettingsViewModel model(config(fixture));
        model.signIn();
        QTRY_COMPARE(fixture.browser_calls, 1);
        QVERIFY(model.connecting());
        QCOMPARE(model.connectionStatus(), QStringLiteral("Connecting…"));
        const auto uri = oauth_fixture::redirect(fixture.authorization);
        model.signIn();
        QCOMPARE(fixture.browser_calls, 1);
        const sync::AuthError in_progress{sync::AuthErrorKind::already_in_progress};
        QCOMPARE(model.error(), QString::fromStdString(in_progress.description()));
        model.cancelSignIn();
        QTRY_VERIFY(!model.connecting());
        QVERIFY(oauth_fixture::port_closed(uri));
        QVERIFY(model.authenticated());
        QCOMPARE(model.connectionStatus(), QStringLiteral("Connected"));
        model.signOut();
        QVERIFY(!model.authenticated());
        QVERIFY(!std::filesystem::exists(fixture.credentials()));
        QVERIFY(model.error().isEmpty());
        model.signIn();
        QTRY_COMPARE(fixture.browser_calls, 2);
        fixture.endpoint.enqueue({200, oauth_fixture::exchange_json});
        const auto auth = fixture.authorization;
        oauth_fixture::callback(oauth_fixture::redirect(auth),
                                "/?code=fixture&state=" + oauth_fixture::state(auth));
        QTRY_VERIFY(!model.connecting());
        QVERIFY(model.authenticated());
        QCOMPARE(model.connectionStatus(), QStringLiteral("Connected"));
    }

    void manual_sync_without_authentication() {
        oauth_fixture::AuthFixture fixture;
        QVERIFY(fixture.start());
        ttu_fixture::Library library;
        QVERIFY(library.start());
        auto options = config(fixture);
        options.data_root = library.storage.app_directory().string();
        SyncSettingsViewModel model(std::move(options));
        model.syncBook(QString::fromStdString(library.book.folder));
        QCOMPARE(model.syncError(), QStringLiteral("Not authenticated\nPlease sign in"));
        QVERIFY(fixture.endpoint.requests().empty());
        model.clearSyncError();
        QVERIFY(model.syncError().isEmpty());
    }

    void sign_in_clears_folder_caches() {
        oauth_fixture::AuthFixture fixture;
        QVERIFY(fixture.start());
        ttu_fixture::Library library;
        QVERIFY(library.start());
        auto options = config(fixture);
        QVERIFY(authorize_library(fixture, library, options));
        fixture.endpoint.enable_tree();
        ttu_fixture::seed_folders(fixture.endpoint);
        SyncSettingsViewModel model(std::move(options));
        QSignalSpy finished(&model, &SyncSettingsViewModel::syncFinished);
        const auto folder = QString::fromStdString(library.book.folder);
        model.syncBook(folder);
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(fixture.endpoint.requests().size(), 3);
        model.signIn();
        QTRY_COMPARE(fixture.browser_calls, 1);
        fixture.endpoint.enqueue({200, oauth_fixture::exchange_json});
        const auto auth = fixture.authorization;
        oauth_fixture::callback(oauth_fixture::redirect(auth),
                                "/?code=fixture&state=" + oauth_fixture::state(auth));
        QTRY_VERIFY(!model.connecting());
        const auto before = fixture.endpoint.requests().size();
        model.syncBook(folder);
        QTRY_COMPARE(finished.size(), 2);
        QCOMPARE(fixture.endpoint.requests().size() - before, 3);
    }

    void sign_out_clears_folder_caches() {
        oauth_fixture::AuthFixture fixture;
        QVERIFY(fixture.start());
        ttu_fixture::Library library;
        QVERIFY(library.start());
        auto options = config(fixture);
        QVERIFY(authorize_library(fixture, library, options));
        fixture.endpoint.enable_tree();
        ttu_fixture::seed_folders(fixture.endpoint);
        SyncSettingsViewModel model(std::move(options));
        QSignalSpy finished(&model, &SyncSettingsViewModel::syncFinished);
        const auto folder = QString::fromStdString(library.book.folder);
        model.syncBook(folder);
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(fixture.endpoint.requests().size(), 3);
        model.signOut();
        QVERIFY(!model.authenticated());
        QVERIFY(sync::CredentialsStore(library.storage.app_directory() / "sync/credentials.json")
                    .save({"access", "refresh", oauth_fixture::client_id, {}}));
        const auto before = fixture.endpoint.requests().size();
        model.syncBook(folder);
        QTRY_COMPARE(finished.size(), 2);
        QCOMPARE(fixture.endpoint.requests().size() - before, 3);
    }

    void manual_sync_unknown_folder() {
        oauth_fixture::AuthFixture fixture;
        QVERIFY(fixture.start());
        ttu_fixture::Library library;
        QVERIFY(library.start());
        auto options = config(fixture);
        QVERIFY(authorize_library(fixture, library, options));
        SyncSettingsViewModel model(std::move(options));
        model.syncBook(QStringLiteral("missing"));
        QCOMPARE(model.syncError(), QStringLiteral("Book not found"));
        QVERIFY(!model.syncing());
        QVERIFY(fixture.endpoint.requests().empty());
    }

    void manual_sync_result_kinds_data() {
        QTest::addColumn<bool>("exporting");
        QTest::newRow("import") << false;
        QTest::newRow("export") << true;
    }

    void manual_sync_result_kinds() {
        QFETCH(bool, exporting);
        oauth_fixture::AuthFixture fixture;
        QVERIFY(fixture.start());
        ttu_fixture::Library library;
        QVERIFY(library.start());
        if (exporting) {
            QVERIFY(library.bookmark(600, ttu_fixture::remote_ms + 2000));
        }
        auto options = config(fixture);
        QVERIFY(authorize_library(fixture, library, options));
        fixture.endpoint.enable_tree();
        ttu_fixture::seed_folders(fixture.endpoint);
        ttu_fixture::seed_media(fixture.endpoint);
        SyncSettingsViewModel model(std::move(options));
        QSignalSpy finished(&model, &SyncSettingsViewModel::syncFinished);
        model.syncBook(QString::fromStdString(library.book.folder));
        QTRY_COMPARE(finished.size(), 1);
        using Kind = sync::TtuResult::Kind;
        QCOMPARE(finished.front(),
                 (QVariantList{int(exporting ? Kind::exported : Kind::imported),
                               QStringLiteral("Display Title"), exporting ? 600 : 250}));
        if (!exporting) {
            QCOMPARE(library.storage.load_bookmark(library.book.folder),
                     (std::optional{books::Bookmark{1, 0.0625, 250,
                                                    ttu_fixture::remote_ms / 1000.0 -
                                                        ttu_fixture::unix_reference}}));
        } else {
            const auto& requests = fixture.endpoint.requests();
            const auto patch = std::ranges::find_if(requests, [](const auto& request) {
                return request.method == "PATCH" && request.path == "/upload/drive/v3/files/p";
            });
            QVERIFY(patch != requests.end());
            const auto media = QJsonDocument::fromJson(patch->media).object();
            QCOMPARE(media.value("lastBookmarkModified").toInteger(), 1690000002000LL);
            QCOMPARE(media.value("exploredCharCount").toInt(), 600);
        }
    }

    // UserConfig.syncProvider: an explicit gdrive stays; without one,
    // enabling sync resolves to ttu.
    void provider_follows_store_data() {
        QTest::addColumn<QByteArray>("settings");
        QTest::addColumn<QString>("before");
        QTest::addColumn<QString>("after");
        QTest::newRow("explicit gdrive") << QByteArray(R"({"syncProvider":"gdrive"})")
                                         << QStringLiteral("gdrive") << QStringLiteral("gdrive");
        QTest::newRow("implicit") << QByteArray("{}") << QStringLiteral("gdrive")
                                  << QStringLiteral("ttu");
    }

    void provider_follows_store() {
        QFETCH(QByteArray, settings);
        QFETCH(QString, before);
        QFETCH(QString, after);
        oauth_fixture::AuthFixture fixture;
        QVERIFY(fixture.start());
        QVERIFY(oauth_fixture::write(fixture.settings(), settings));
        SyncSettingsViewModel model(config(fixture));
        QCOMPARE(model.provider(), before);
        QSignalSpy changed(&model, &SyncSettingsViewModel::providerChanged);
        model.setEnabled(true);
        QCOMPARE(model.provider(), after);
        QCOMPARE(changed.size(), before == after ? 0 : 1);
    }

    // With sync disabled and no explicit provider, a client ID alone selects ttu.
    void provider_follows_client_id() {
        oauth_fixture::AuthFixture fixture;
        QVERIFY(fixture.start());
        QVERIFY(oauth_fixture::write(fixture.settings(), "{}"));
        SyncSettingsViewModel model(config(fixture));
        QCOMPARE(model.provider(), QStringLiteral("gdrive"));
        QSignalSpy changed(&model, &SyncSettingsViewModel::providerChanged);
        QString seen;
        connect(&model, &SyncSettingsViewModel::clientIdChanged, &model,
                [&] { seen = model.provider(); });
        model.setClientId(QString::fromLatin1(oauth_fixture::client_id));
        QCOMPARE(model.provider(), QStringLiteral("ttu"));
        QCOMPARE(seen, QStringLiteral("ttu"));
        QCOMPARE(changed.size(), 1);
        model.setClientId({});
        QCOMPARE(model.provider(), QStringLiteral("gdrive"));
        QCOMPARE(changed.size(), 2);
    }

    // BookCell's manual Sync menu passes .importFromTtu or .exportToTtu, which
    // win over the bookmark comparison.
    void manual_sync_forced_direction_data() {
        QTest::addColumn<QString>("direction");
        QTest::newRow("import over newer local") << QStringLiteral("import");
        QTest::newRow("export over newer remote") << QStringLiteral("export");
    }

    void manual_sync_forced_direction() {
        QFETCH(QString, direction);
        const bool exporting = direction == QStringLiteral("export");
        oauth_fixture::AuthFixture fixture;
        QVERIFY(fixture.start());
        ttu_fixture::Library library;
        QVERIFY(library.start());
        const auto offset = exporting ? -2000 : 2000;
        QVERIFY(library.bookmark(600, ttu_fixture::remote_ms + offset));
        auto options = config(fixture);
        QVERIFY(authorize_library(fixture, library, options));
        fixture.endpoint.enable_tree();
        ttu_fixture::seed_folders(fixture.endpoint);
        ttu_fixture::seed_media(fixture.endpoint);
        SyncSettingsViewModel model(std::move(options));
        QSignalSpy finished(&model, &SyncSettingsViewModel::syncFinished);
        model.syncBook(QString::fromStdString(library.book.folder), direction);
        QTRY_COMPARE(finished.size(), 1);
        using Kind = sync::TtuResult::Kind;
        QCOMPARE(finished.front(),
                 (QVariantList{int(exporting ? Kind::exported : Kind::imported),
                               QStringLiteral("Display Title"), exporting ? 600 : 250}));
    }

    void manual_sync_uses_shared_caches_and_signals() {
        oauth_fixture::AuthFixture fixture;
        QVERIFY(fixture.start());
        ttu_fixture::Library library;
        QVERIFY(library.start());
        auto options = config(fixture);
        const auto root = library.storage.app_directory();
        options.data_root = root.string();
        QVERIFY(
            oauth_fixture::write(root / "settings.json", oauth_fixture::read(fixture.settings())));
        QVERIFY(sync::CredentialsStore(root / "sync/credentials.json")
                    .save({"access", "refresh", oauth_fixture::client_id, {}}));
        fixture.endpoint.enable_tree();
        ttu_fixture::seed_folders(fixture.endpoint);
        SyncSettingsViewModel model(std::move(options));
        QSignalSpy finished(&model, &SyncSettingsViewModel::syncFinished);
        QSignalSpy failed(&model, &SyncSettingsViewModel::syncFailed);
        const auto folder = QString::fromStdString(library.book.folder);
        model.syncBook(folder);
        QVERIFY(model.syncing());
        model.syncBook(folder);
        QTRY_COMPARE(finished.size(), 1);
        QVERIFY(!model.syncing());
        QCOMPARE(
            finished.front(),
            (QVariantList{int(sync::TtuResult::Kind::synced), QStringLiteral("Display Title"), 0}));
        QCOMPARE(fixture.endpoint.requests().size(), 3);
        model.syncBook(folder);
        QTRY_COMPARE(finished.size(), 2);
        QCOMPARE(fixture.endpoint.requests().size(), 4);
        model.clearCache();
        QVERIFY(model.authenticated());
        model.syncBook(folder);
        QTRY_COMPARE(finished.size(), 3);
        QCOMPARE(fixture.endpoint.requests().size(), 7);
        fixture.endpoint.enqueue({500, {}});
        model.syncBook(folder);
        QTRY_COMPARE(failed.size(), 1);
        QVERIFY(!model.syncing());
        QVERIFY(!model.syncError().isEmpty());
        QCOMPARE(failed.front().front().toString(), model.syncError());
    }

    // Progress conflicts (owner decisions in the header): the bookshelf entry
    // asks in the main window and changes nothing.
    void bookshelf_conflict_asks_in_the_library() {
        ConflictSetup setup;
        QVERIFY(setup.start());
        auto& model = *setup.model;
        QSignalSpy changed(&model, &SyncSettingsViewModel::conflictChanged);
        QSignalSpy finished(&model, &SyncSettingsViewModel::syncFinished);
        QVERIFY(setup.conflict_from_bookshelf());
        QVERIFY(changed.size() >= 1);
        QCOMPARE(model.conflictFolder(), setup.folder);
        QCOMPARE(model.conflictTitle(), QStringLiteral("Display Title"));
        QCOMPARE(model.conflictPlace(), QStringLiteral("library"));
        QCOMPARE(model.conflictLocalProgress(), 0.6);
        QCOMPARE(model.conflictLocalDate(),
                 QDateTime::fromMSecsSinceEpoch(ttu_fixture::remote_ms + 3000, QTimeZone::utc()));
        QCOMPARE(model.conflictRemoteProgress(), 0.25);
        QCOMPARE(model.conflictRemoteDate(),
                 QDateTime::fromMSecsSinceEpoch(ttu_fixture::remote_ms, QTimeZone::utc()));
        QCOMPARE(finished.size(), 1);
        QCOMPARE(finished.front().front().toInt(), int(sync::TtuResult::Kind::conflict));
        QCOMPARE(setup.uploads(), 0);
        QCOMPARE(setup.bookmark(), std::optional{ConflictSetup::local()});
    }

    // The open sync asks over the open book and reports nothing imported.
    void reader_open_conflict_asks_in_the_reader() {
        ConflictSetup setup;
        QVERIFY(setup.start());
        auto& model = *setup.model;
        QSignalSpy reader(&model, &SyncSettingsViewModel::readerSyncFinished);
        model.syncReaderOpen(setup.folder);
        QTRY_COMPARE_WITH_TIMEOUT(reader.size(), 1, 5000);
        QCOMPARE(reader.front(), (QVariantList{setup.folder, false}));
        QVERIFY(model.hasConflict());
        QCOMPARE(model.conflictPlace(), QStringLiteral("reader"));
        QCOMPARE(model.conflictFolder(), setup.folder);
        QCOMPARE(setup.uploads(), 0);
        QCOMPARE(setup.bookmark(), std::optional{ConflictSetup::local()});
    }

    // The close no longer forces an export: over a conflict it uploads
    // nothing and asks in the main window.
    void reader_close_conflict_uploads_nothing_and_asks_in_the_library() {
        ConflictSetup setup;
        QVERIFY(setup.start());
        auto& model = *setup.model;
        model.syncReaderClose(setup.folder, true);
        QVERIFY(model.syncing());
        QTRY_VERIFY_WITH_TIMEOUT(!model.syncing(), 5000);
        QVERIFY(model.hasConflict());
        QCOMPARE(model.conflictPlace(), QStringLiteral("library"));
        QCOMPARE(setup.uploads(), 0);
        QCOMPARE(setup.bookmark(), std::optional{ConflictSetup::local()});
    }

    // Closing without a bookmark write while the open sync's question is
    // pending moves it to the main window without syncing again.
    void reader_close_moves_a_pending_reader_question() {
        ConflictSetup setup;
        QVERIFY(setup.start());
        auto& model = *setup.model;
        QSignalSpy reader(&model, &SyncSettingsViewModel::readerSyncFinished);
        model.syncReaderOpen(setup.folder);
        QTRY_COMPARE_WITH_TIMEOUT(reader.size(), 1, 5000);
        QCOMPARE(model.conflictPlace(), QStringLiteral("reader"));
        const auto requests = setup.fixture.endpoint.requests().size();
        QSignalSpy changed(&model, &SyncSettingsViewModel::conflictChanged);
        model.syncReaderClose(setup.folder, false);
        QVERIFY(!model.syncing());
        QCOMPARE(changed.size(), 1);
        QVERIFY(model.hasConflict());
        QCOMPARE(model.conflictPlace(), QStringLiteral("library"));
        QTest::qWait(200);
        QCOMPARE(setup.fixture.endpoint.requests().size(), requests);
    }

    // Keep this device exports the local position and clears the question.
    void keep_this_device_exports_and_clears() {
        ConflictSetup setup;
        QVERIFY(setup.start());
        auto& model = *setup.model;
        QVERIFY(setup.conflict_from_bookshelf());
        QSignalSpy resolved(&model, &SyncSettingsViewModel::conflictResolved);
        QSignalSpy finished(&model, &SyncSettingsViewModel::syncFinished);
        QSignalSpy changed(&model, &SyncSettingsViewModel::conflictChanged);
        model.keepThisDevice();
        QVERIFY(!model.hasConflict());
        QCOMPARE(changed.size(), 1);
        QVERIFY(model.syncing());
        QTRY_COMPARE_WITH_TIMEOUT(resolved.size(), 1, 5000);
        QCOMPARE(resolved.front(), (QVariantList{setup.folder, false}));
        QVERIFY(!model.syncing());
        QCOMPARE(finished.size(), 0);
        QVERIFY(model.syncError().isEmpty());
        const auto& requests = setup.fixture.endpoint.requests();
        const auto patch = std::ranges::find_if(requests, [](const auto& request) {
            return request.method == "PATCH" && request.path == "/upload/drive/v3/files/p";
        });
        QVERIFY(patch != requests.end());
        const auto media = QJsonDocument::fromJson(patch->media).object();
        QCOMPARE(media.value("exploredCharCount").toInt(), 600);
        QCOMPARE(media.value("lastBookmarkModified").toInteger(), ttu_fixture::remote_ms + 3000);
    }

    // Use the other device imports the remote position and tells an open
    // reader to reload it.
    void use_other_device_imports_and_reloads() {
        ConflictSetup setup;
        QVERIFY(setup.start());
        auto& model = *setup.model;
        QVERIFY(setup.conflict_from_bookshelf());
        QSignalSpy resolved(&model, &SyncSettingsViewModel::conflictResolved);
        QSignalSpy reader(&model, &SyncSettingsViewModel::readerSyncFinished);
        model.useOtherDevice();
        QVERIFY(!model.hasConflict());
        QTRY_COMPARE_WITH_TIMEOUT(resolved.size(), 1, 5000);
        QCOMPARE(resolved.front(), (QVariantList{setup.folder, true}));
        QCOMPARE(reader.size(), 1);
        QCOMPARE(reader.front(), (QVariantList{setup.folder, true}));
        QCOMPARE(setup.uploads(), 0);
        QCOMPARE(
            setup.bookmark(),
            (std::optional{books::Bookmark{
                1, 0.0625, 250, ttu_fixture::remote_ms / 1000.0 - ttu_fixture::unix_reference}}));
    }

    // Decide later writes nothing; the next sync of the book asks again.
    void decide_later_writes_nothing_and_asks_again() {
        ConflictSetup setup;
        QVERIFY(setup.start());
        auto& model = *setup.model;
        QVERIFY(setup.conflict_from_bookshelf());
        const auto requests = setup.fixture.endpoint.requests().size();
        QSignalSpy changed(&model, &SyncSettingsViewModel::conflictChanged);
        model.decideLater();
        QCOMPARE(changed.size(), 1);
        QVERIFY(!model.hasConflict());
        QCOMPARE(model.conflictPlace(), QString());
        QVERIFY(!model.syncing());
        QTest::qWait(200);
        QCOMPARE(setup.fixture.endpoint.requests().size(), requests);
        QCOMPARE(setup.bookmark(), std::optional{ConflictSetup::local()});
        QSignalSpy reader(&model, &SyncSettingsViewModel::readerSyncFinished);
        model.syncReaderOpen(setup.folder);
        QTRY_COMPARE_WITH_TIMEOUT(reader.size(), 1, 5000);
        QVERIFY(model.hasConflict());
        QCOMPARE(model.conflictPlace(), QStringLiteral("reader"));
    }

    // The answers need a pending conflict.
    void answers_need_a_pending_conflict() {
        ConflictSetup setup;
        QVERIFY(setup.start());
        auto& model = *setup.model;
        QSignalSpy changed(&model, &SyncSettingsViewModel::conflictChanged);
        QSignalSpy resolved(&model, &SyncSettingsViewModel::conflictResolved);
        model.keepThisDevice();
        model.useOtherDevice();
        model.decideLater();
        QVERIFY(!model.syncing());
        QTest::qWait(200);
        QVERIFY(setup.fixture.endpoint.requests().empty());
        QCOMPARE(changed.size(), 0);
        QCOMPARE(resolved.size(), 0);
        // Without one, a conflict found by a sync is what enables them.
        QVERIFY(setup.conflict_from_bookshelf());
        QVERIFY(changed.size() >= 1);
    }

    // A later result for the same book without a conflict clears the
    // question: here Drive reaches this device's position.
    void a_clean_result_clears_the_question() {
        ConflictSetup setup;
        QVERIFY(setup.start());
        auto& model = *setup.model;
        QVERIFY(setup.conflict_from_bookshelf());
        setup.fixture.endpoint.put_file(
            "p", "progress_1_6_1690000005000_0.6.json", "book-id",
            R"({"dataId":7,"exploredCharCount":600,"progress":0.6,"lastBookmarkModified":1690000005000})");
        QSignalSpy changed(&model, &SyncSettingsViewModel::conflictChanged);
        model.syncBook(setup.folder);
        QTRY_VERIFY_WITH_TIMEOUT(!model.syncing(), 5000);
        QVERIFY(!model.hasConflict());
        QCOMPARE(changed.size(), 1);
        QCOMPARE(setup.uploads(), 0);
    }
};

QTEST_GUILESS_MAIN(SyncSettingsViewModelTest)
#include "tst_sync_settings_view_model.moc"
