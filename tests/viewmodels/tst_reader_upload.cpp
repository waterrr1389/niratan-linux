// SPDX-License-Identifier: GPL-3.0-or-later
// The upload while reading of viewmodels/sync/sync_settings_view_model.h,
// following NativeMac/NativeReaderView.swift (scheduleAutoExport,
// runAutoExport, flushAutoSync): a bookmark or playback write starts one
// delay that later writes do not restart, the pending upload runs when it
// ends, the close cancels it, and a command arriving during a running sync
// waits for it. Where Swift has no rule the conflict rules apply: the
// upload never writes over a moved Drive file and a conflict asks in the
// reader once per open.
//
// Timing: the gate runs these on busy cores, so no result depends on a
// wall-clock margin. Every test but one keeps a one-hour delay that cannot
// end by itself and ends it with run_reader_upload_now; "not restarted" is
// read from the delay's own remaining time, and "nothing more is sent" from
// the model having no delay and no pending upload. upload_waits_for_the_delay
// lets a short real delay run and only waits, generously, for its outcome.

#include "fakes/oauth_fixture.h"
#include "fakes/ttu_fixture.h"
#include "services/storage/app_paths.h"
#include "services/sync/oauth_credentials.h"
#include "viewmodels/reader/reader_view_model.h"
#include "viewmodels/sync/sync_settings_view_model.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTest>

#include <algorithm>

#include "data_root.h"
#include "reader/reader_book_fixture.h"
#include "support/sync_book.h"

using namespace niratan;
using namespace std::chrono_literals;
using viewmodels::ReaderViewModel;
using viewmodels::SyncSettingsViewModel;

namespace {

constexpr std::chrono::milliseconds kLongDelay = 1h;
// How long a test waits for an outcome; only reached when the test fails.
constexpr int kOutcome = 15000;

// A book that last agreed with Drive at remote_ms on both sides.
struct Setup {
    oauth_fixture::AuthFixture fixture;
    ttu_fixture::Library library;
    std::unique_ptr<SyncSettingsViewModel> model;
    QString folder;
    std::filesystem::path book_path;

    bool start(QByteArray extra_settings = {}) {
        if (!fixture.start() || !library.start() ||
            !library.bookmark(250, ttu_fixture::remote_ms)) {
            return false;
        }
        book_path = library.path();
        return configure(library.storage.app_directory(), extra_settings);
    }

    // The same book stored as the reader opens it, in the data root a
    // niratan::test::TempDataRoot set up: chapter 1 at 250 characters (10 in
    // chapter 0, 1000 in chapter 1).
    bool start_in_data_root() {
        const auto root = storage::data_root();
        const books::BookStorage storage(root);
        if (!fixture.start() ||
            !test::make_sync_book(QString::fromStdString(library.book.folder), 10, 1000) ||
            !storage.save_bookmark(
                library.book.folder,
                {1, 0.24, 250, ttu_fixture::remote_ms / 1000.0 - ttu_fixture::unix_reference})) {
            return false;
        }
        book_path = root / "Books" / library.book.folder;
        return configure(root, {});
    }

    bool configure(const std::filesystem::path& root, const QByteArray& extra_settings) {
        if (!baseline(ttu_fixture::remote_ms, ttu_fixture::remote_ms)) {
            return false;
        }
        auto settings = QJsonDocument::fromJson(oauth_fixture::read(fixture.settings())).object();
        const auto extra = QJsonDocument::fromJson(extra_settings).object();
        for (auto it = extra.begin(); it != extra.end(); ++it) {
            settings.insert(it.key(), it.value());
        }
        if (!oauth_fixture::write(root / "settings.json", QJsonDocument(settings).toJson()) ||
            !sync::CredentialsStore(root / "sync/credentials.json")
                 .save({"access", "refresh", oauth_fixture::client_id, {}})) {
            return false;
        }
        fixture.endpoint.enable_tree();
        ttu_fixture::seed_folders(fixture.endpoint);
        ttu_fixture::seed_media(fixture.endpoint);
        model = std::make_unique<SyncSettingsViewModel>(SyncSettingsViewModel::Config{
            root.string(), fixture.config(), fixture.endpoint.base_url(), QTimeZone::utc()});
        model->setEnabled(true);
        model->setAutoSync(true);
        model->set_reader_upload_delay(kLongDelay);
        folder = QString::fromStdString(library.book.folder);
        return true;
    }

    bool baseline(std::int64_t local, std::int64_t remote) const {
        const QJsonObject object{{"localModified", qint64{local}},
                                 {"remoteModified", qint64{remote}}};
        return ttu_fixture::write(book_path / "ttu_sync_baseline.json",
                                  QJsonDocument(object).toJson());
    }

    // The reader saved this position at `ms`.
    bool read_to(int characters, std::int64_t ms) { return library.bookmark(characters, ms); }

    std::vector<const FakeDriveServer::Request*> progress_uploads() const {
        std::vector<const FakeDriveServer::Request*> out;
        for (const auto& request : fixture.endpoint.requests()) {
            if (request.method == "PATCH" && request.path == "/upload/drive/v3/files/p") {
                out.push_back(&request);
            }
        }
        return out;
    }

    qsizetype uploads() const {
        return std::ranges::count_if(fixture.endpoint.requests(), [](const auto& request) {
            return request.path.startsWith(QStringLiteral("/upload/"));
        });
    }

    static int characters(const FakeDriveServer::Request* request) {
        return QJsonDocument::fromJson(request->media).object().value("exploredCharCount").toInt();
    }
};

}  // namespace

class ReaderUploadTest : public QObject {
    Q_OBJECT

   private slots:
    // scheduleAutoExport: the real delay runs; nothing is sent when the save
    // is relayed, and once the delay ends the pending upload sends the
    // position the reader saved. Only the outcome is awaited, generously.
    void upload_waits_for_the_delay() {
        Setup setup;
        QVERIFY(setup.start());
        auto& model = *setup.model;
        model.set_reader_upload_delay(200ms);
        QVERIFY(setup.read_to(600, ttu_fixture::remote_ms + 60000));
        model.readerBookmarkSaved(setup.folder);
        QVERIFY(model.reader_upload_scheduled());
        QVERIFY(!model.syncing());
        QVERIFY(setup.fixture.endpoint.requests().empty());
        QTRY_COMPARE_WITH_TIMEOUT(setup.progress_uploads().size(), 1U, kOutcome);
        QCOMPARE(Setup::characters(setup.progress_uploads().front()), 600);
        QTRY_VERIFY_WITH_TIMEOUT(!model.syncing(), kOutcome);
        QVERIFY(!model.reader_upload_scheduled());
        QVERIFY(!model.hasConflict());
    }

    // guard debounceTask == nil: a later save marks the upload pending but
    // does not restart the delay (its remaining time only shrinks), and the
    // one upload carries the latest save.
    void later_saves_do_not_restart_the_delay() {
        Setup setup;
        QVERIFY(setup.start());
        auto& model = *setup.model;
        QVERIFY(setup.read_to(600, ttu_fixture::remote_ms + 60000));
        model.readerBookmarkSaved(setup.folder);
        QVERIFY(model.reader_upload_scheduled());
        const auto first = model.reader_upload_remaining();
        QVERIFY(first > 0ms && first <= kLongDelay);
        QTest::qWait(20);
        QVERIFY(setup.read_to(700, ttu_fixture::remote_ms + 61000));
        model.readerBookmarkSaved(setup.folder);
        // A restart would set it back to the whole delay.
        QVERIFY(model.reader_upload_remaining() < first);
        QVERIFY(setup.fixture.endpoint.requests().empty());
        model.run_reader_upload_now();
        QTRY_COMPARE_WITH_TIMEOUT(setup.progress_uploads().size(), 1U, kOutcome);
        QCOMPARE(Setup::characters(setup.progress_uploads().front()), 700);
        QTRY_VERIFY_WITH_TIMEOUT(!model.syncing(), kOutcome);
        // Nothing is left to send: no delay runs and ending one sends nothing.
        QVERIFY(!model.reader_upload_scheduled());
        model.run_reader_upload_now();
        QVERIFY(!model.syncing());
        QCOMPARE(setup.progress_uploads().size(), 1U);
    }

    // autoSyncEnabled: sync on, Auto Sync on, provider ttu; otherwise a save
    // schedules nothing.
    void upload_needs_auto_sync_data() {
        QTest::addColumn<QString>("off");
        QTest::newRow("sync disabled") << QStringLiteral("enabled");
        QTest::newRow("auto sync off") << QStringLiteral("auto");
        QTest::newRow("gdrive provider") << QStringLiteral("provider");
    }

    void upload_needs_auto_sync() {
        QFETCH(QString, off);
        Setup setup;
        QVERIFY(setup.start(off == "provider" ? R"({"syncProvider":"gdrive"})" : QByteArray{}));
        auto& model = *setup.model;
        if (off == "enabled") {
            model.setEnabled(false);
        } else if (off == "auto") {
            model.setAutoSync(false);
        }
        QVERIFY(!model.auto_sync_enabled());
        QVERIFY(setup.read_to(600, ttu_fixture::remote_ms + 60000));
        model.readerBookmarkSaved(setup.folder);
        model.readerPlaybackSaved(setup.folder);
        QVERIFY(!model.reader_upload_scheduled());
        model.run_reader_upload_now();
        QVERIFY(!model.syncing());
        QVERIFY(setup.fixture.endpoint.requests().empty());
    }

    // onPlayback schedules only while syncAudioBook (Sasayaki and its sync).
    void playback_saves_need_audiobook_sync_data() {
        QTest::addColumn<bool>("audio");
        QTest::newRow("audiobook sync on") << true;
        QTest::newRow("audiobook sync off") << false;
    }

    void playback_saves_need_audiobook_sync() {
        QFETCH(bool, audio);
        Setup setup;
        QVERIFY(setup.start(R"({"enableSasayaki":true})"));
        auto& model = *setup.model;
        model.setSyncAudioBook(audio);
        QCOMPARE(model.sasayakiEnabled() && model.syncAudioBook(), audio);
        model.readerPlaybackSaved(setup.folder);
        QCOMPARE(model.reader_upload_scheduled(), audio);
    }

    // The conflict rules win over Swift's forced export: with only Drive
    // moved, the upload neither writes over it nor pulls it under the reader.
    void upload_never_writes_over_a_moved_drive_file() {
        Setup setup;
        QVERIFY(setup.start());
        auto& model = *setup.model;
        QVERIFY(setup.baseline(ttu_fixture::remote_ms - 5000, ttu_fixture::remote_ms - 8000));
        QVERIFY(setup.read_to(100, ttu_fixture::remote_ms - 5000));
        model.readerBookmarkSaved(setup.folder);
        model.run_reader_upload_now();
        QVERIFY(model.syncing());
        QTRY_VERIFY_WITH_TIMEOUT(!model.syncing(), kOutcome);
        QVERIFY(!setup.fixture.endpoint.requests().empty());
        QCOMPARE(setup.uploads(), 0);
        QCOMPARE(setup.library.storage.load_bookmark(setup.library.book.folder)->character_count,
                 100);
        QVERIFY(!model.hasConflict());
    }

    // A conflict found while reading asks in the reader. After "decide
    // later" the uploads of that open stay quiet; the close asks in the main
    // window.
    void upload_conflict_asks_in_the_reader_once() {
        Setup setup;
        QVERIFY(setup.start());
        auto& model = *setup.model;
        QVERIFY(setup.baseline(ttu_fixture::remote_ms - 10000, ttu_fixture::remote_ms - 10000));
        QVERIFY(setup.read_to(600, ttu_fixture::remote_ms + 60000));
        model.readerBookmarkSaved(setup.folder);
        model.run_reader_upload_now();
        QTRY_VERIFY_WITH_TIMEOUT(!model.syncing(), kOutcome);
        QVERIFY(model.hasConflict());
        QCOMPARE(model.conflictPlace(), QStringLiteral("reader"));
        model.decideLater();

        QSignalSpy changed(&model, &SyncSettingsViewModel::conflictChanged);
        QVERIFY(setup.read_to(650, ttu_fixture::remote_ms + 70000));
        model.readerBookmarkSaved(setup.folder);
        model.run_reader_upload_now();
        QVERIFY(model.syncing());
        QTRY_VERIFY_WITH_TIMEOUT(!model.syncing(), kOutcome);
        QVERIFY(!model.hasConflict());
        QCOMPARE(changed.size(), 0);
        QCOMPARE(setup.uploads(), 0);

        model.syncReaderClose(setup.folder, true);
        QTRY_VERIFY_WITH_TIMEOUT(!model.syncing(), kOutcome);
        QVERIFY(model.hasConflict());
        QCOMPARE(model.conflictPlace(), QStringLiteral("library"));
        QCOMPARE(setup.uploads(), 0);
    }

    // flushAutoSync cancels the delay and sends once.
    void close_cancels_the_pending_upload() {
        Setup setup;
        QVERIFY(setup.start());
        auto& model = *setup.model;
        QVERIFY(setup.read_to(600, ttu_fixture::remote_ms + 60000));
        model.readerBookmarkSaved(setup.folder);
        QVERIFY(model.reader_upload_scheduled());
        model.syncReaderClose(setup.folder, true);
        QVERIFY(!model.reader_upload_scheduled());
        QTRY_COMPARE_WITH_TIMEOUT(setup.progress_uploads().size(), 1U, kOutcome);
        QTRY_VERIFY_WITH_TIMEOUT(!model.syncing(), kOutcome);
        // The close took the pending upload: ending a delay sends nothing.
        model.run_reader_upload_now();
        QVERIFY(!model.syncing());
        QCOMPARE(setup.progress_uploads().size(), 1U);
    }

    // runAutoExport awaits the export in flight: an upload whose delay ends
    // during another sync runs after it.
    void delayed_upload_waits_for_a_running_sync() {
        Setup setup;
        QVERIFY(setup.start());
        auto& model = *setup.model;
        QVERIFY(setup.read_to(600, ttu_fixture::remote_ms + 60000));
        model.readerBookmarkSaved(setup.folder);
        setup.fixture.endpoint.hold_next(QStringLiteral("/drive/v3/files"));
        // The open sync of the same book is import-only and skips the push.
        model.syncReaderOpen(setup.folder);
        QVERIFY(model.syncing());
        QTRY_VERIFY_WITH_TIMEOUT(!setup.fixture.endpoint.requests().empty(), kOutcome);
        model.run_reader_upload_now();
        // The held request keeps the open sync running, so nothing can upload.
        QTest::qWait(100);
        QCOMPARE(setup.uploads(), 0);
        setup.fixture.endpoint.release();
        QTRY_COMPARE_WITH_TIMEOUT(setup.progress_uploads().size(), 1U, kOutcome);
        QCOMPARE(Setup::characters(setup.progress_uploads().front()), 600);
    }

    // ReaderWindow's close while an upload waits on Drive: the reader turns a
    // page, the window closes (prepareForClose, then syncReaderClose with the
    // edited flag read before it), and only then does Drive answer the
    // upload. The page turned last stays on disk, and the close sends it.
    void close_during_an_upload_sends_the_page_turned_meanwhile() {
        test::TempDataRoot data_root;
        QVERIFY(data_root.isValid());
        Setup setup;
        QVERIFY(setup.start_in_data_root());
        auto& model = *setup.model;
        ReaderViewModel reader(0);
        QVERIFY(reader.openBook(setup.folder));
        test::complete_restore(reader);
        QCOMPARE(reader.character_offset(), 250);
        // ReaderPage relays every bookmark write.
        connect(&reader, &ReaderViewModel::bookmarkSaved, &model,
                [&] { model.readerBookmarkSaved(setup.folder); });

        reader.updateChapterProgress(0.5);
        QCOMPARE(reader.character_offset(), 510);
        setup.fixture.endpoint.hold_next(QStringLiteral("/upload/drive/v3/files/p"));
        model.run_reader_upload_now();
        QTRY_COMPARE_WITH_TIMEOUT(setup.progress_uploads().size(), 1U, kOutcome);
        QCOMPARE(Setup::characters(setup.progress_uploads().front()), 510);

        reader.updateChapterProgress(0.7);
        QCOMPARE(reader.character_offset(), 710);
        const auto folder = reader.book_folder();
        const bool edited = reader.bookmark_edited();
        reader.prepareForClose();
        model.syncReaderClose(folder, edited);
        QSignalSpy syncing(&model, &SyncSettingsViewModel::syncingChanged);
        setup.fixture.endpoint.release();

        // The upload finishes, the close starts, the close finishes.
        QTRY_COMPARE_WITH_TIMEOUT(syncing.size(), 3, kOutcome);
        QVERIFY(!model.syncing());
        QCOMPARE(setup.progress_uploads().size(), 2U);
        QCOMPARE(Setup::characters(setup.progress_uploads().back()), 710);
        QVERIFY(!model.hasConflict());
        const auto saved =
            books::BookStorage(storage::data_root()).load_bookmark(setup.library.book.folder);
        QVERIFY(saved);
        QCOMPARE(saved->character_count, 710);
    }

    // A close arriving during a running sync waits for it, then runs.
    void close_waits_for_a_running_sync() {
        Setup setup;
        QVERIFY(setup.start());
        auto& model = *setup.model;
        QVERIFY(setup.read_to(600, ttu_fixture::remote_ms + 60000));
        setup.fixture.endpoint.hold_next(QStringLiteral("/drive/v3/files"));
        QSignalSpy opened(&model, &SyncSettingsViewModel::readerSyncFinished);
        model.syncReaderOpen(setup.folder);
        QVERIFY(model.syncing());
        model.syncReaderClose(setup.folder, true);
        // The held request keeps the open sync running, so nothing can upload.
        QTest::qWait(100);
        QCOMPARE(setup.uploads(), 0);
        setup.fixture.endpoint.release();
        QTRY_COMPARE_WITH_TIMEOUT(opened.size(), 1, kOutcome);
        QTRY_COMPARE_WITH_TIMEOUT(setup.progress_uploads().size(), 1U, kOutcome);
        QTRY_VERIFY_WITH_TIMEOUT(!model.syncing(), kOutcome);
        QVERIFY(model.syncError().isEmpty());
    }
};

QTEST_GUILESS_MAIN(ReaderUploadTest)
#include "tst_reader_upload.moc"
