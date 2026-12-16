// SPDX-License-Identifier: GPL-3.0-or-later
// SyncView.swift connection actions; NativeReaderView.configure and
// BookshelfViewModel.syncBook. Only TTU is effective in this build.
// Failed GlobalSettings writes keep the old value and set error.
// The model owns auth and one shared Drive/sync stack; the app injects
// the browser opener. Manual sync uses importOnly=false; reader open uses true.
//
// Reader auto sync
// ----------------
// Following NativeReaderView.configure's autoSyncEnabled and
// SyncManager.syncBook, auto sync runs only when sync is enabled, Auto Sync is
// on and the provider is ttu; a Google Drive provider never auto-syncs a
// reader. syncReaderOpen is NativeReaderModel.syncOnOpenIfNeeded: one
// import-only sync per open of a book, with the same book data, statistics,
// statistics mode and audiobook options the settings store holds. Each call is
// one open of the book; the page calls it once per bookChanged, so a settings
// change or a page turn never repeats it. It does nothing while sync is
// disabled, Auto Sync is off or the provider is not ttu. readerSyncFinished
// reports the result and whether the sync imported something; the page replays
// it through ReaderViewModel.readerSyncFinished, which reloads only for an
// import. syncReaderClose is flushAutoSync's export: with auto sync on and the
// reader having persisted a bookmark or a pending playback save, it sends the bookmark, statistics
// and audiobook unless the progress decision below says otherwise. While another sync runs it waits
// for it and then runs (see Upload while reading). Both reader commands report failures through
// syncError without raising syncFailed, as Swift swallows them, and neither blocks the reader or
// its window.
//
// Upload while reading
// --------------------
// Following NativeMac/NativeReaderView.swift (scheduleAutoExport,
// runAutoExport, flushAutoSync; persistBookmark and setupSasayakiPlayer's
// onPlayback call scheduleAutoExport). readerBookmarkSaved is relayed for
// every bookmark write and readerPlaybackSaved for every playback position
// write, the latter only counting while Sasayaki and its sync are on
// (syncAudioBook). Either does nothing unless auto_sync_enabled(). Otherwise
// it marks an upload pending for the book and, when no delay is running,
// starts one of 30 s (set_reader_upload_delay changes it); later saves do not
// restart it. When it ends, a pending upload runs: the same decision as the
// close (push_only, never over a moved Drive file and never a pull), with the
// stored options. A conflict it finds asks in the reader; after the reader's
// question is answered with decideLater, uploads while that book stays open
// stay quiet (they still write nothing) and the close asks in the main window.
// An upload failure is not reported, as runAutoExport swallows it with try?;
// the close still reports its own. syncReaderClose cancels the delay and its
// pending upload, then syncs as above, which covers it; syncReaderOpen leaves
// a running delay alone.
//
// A reader command or a delayed upload that arrives while another sync runs
// waits for it and runs next, as runAutoExport awaits the export in flight,
// so the position saved in the session is never dropped. The bookshelf
// commands keep refusing while a sync runs.
//
// Progress conflicts
// ------------------
// Owner decisions; Swift has no ttu prompt. A sync without a direction that
// reports TtuResult::Kind::conflict (ttu_progress.h) changed nothing on either
// side; the model then holds one pending conflict: the book, its title, both
// progress fractions and both dates, and the place that asks. conflictPlace
// is "reader" for the open sync, which asks over the open book, and "library"
// for the bookshelf Sync entry and the reader close, which ask in the main
// window. syncReaderClose no longer forces an export: it syncs with push_only,
// so a close uploads only when Drive is still where both last agreed, and a
// close over a conflict uploads nothing and asks in the main window. A close
// that wrote no bookmark while the open sync's question is still pending moves
// that question to the main window without syncing. A newer conflict
// replaces the pending one; a later result for the same book without a
// conflict clears it.
//
// keepThisDevice exports the book with exportToTtu, useOtherDevice imports it
// with importFromTtu, each with the stored options, and both clear the
// pending conflict when they start. useOtherDevice then emits
// readerSyncFinished(folder, true) so an open reader reloads the imported
// position; both emit conflictResolved on success, and a failure is reported
// through syncError like the reader commands. decideLater clears the pending
// conflict and writes nothing, so the next sync of that book (an open, a
// close, the bookshelf entry) asks again. All three do nothing without a
// pending conflict or while a sync runs. The bookshelf entry still emits
// syncFinished for a conflict, with Kind::conflict, which the result alert
// ignores.
//
// set_instance_drive_base replaces the Drive endpoint the process instance is
// built with and has effect only before the first instance() call; window
// tests point it at a local fake Drive.
//
// statisticsSyncMode is StatisticsSyncMode's stored raw value ("Merge" or
// "Replace"); a change is written immediately and ttu_options passes it for
// imports and exports.

#pragma once

#include "services/sync/oauth_client.h"

#include <QDateTime>
#include <QTimeZone>
#include <QUrl>
#include <QtQmlIntegration/qqmlintegration.h>

#include <chrono>
#include <memory>
#include <optional>
#include <string>

class QQmlEngine;
class QJSEngine;

namespace niratan::books {
struct BookMetadata;
}

namespace niratan::sync {
struct TtuSyncOptions;
}

namespace niratan::viewmodels {

class SyncSettingsViewModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool hasCredentials READ has_credentials NOTIFY credentialsChanged)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(QString syncMode READ syncMode WRITE setSyncMode NOTIFY syncModeChanged)
    // "ttu" or "gdrive", resolved as GlobalSettings::sync_preferences does.
    Q_PROPERTY(QString provider READ provider NOTIFY providerChanged)
    Q_PROPERTY(bool autoSync READ autoSync WRITE setAutoSync NOTIFY autoSyncChanged)
    Q_PROPERTY(QString clientId READ clientId WRITE setClientId NOTIFY clientIdChanged)
    Q_PROPERTY(QString connectionStatus READ connectionStatus NOTIFY connectionStatusChanged)
    Q_PROPERTY(bool connecting READ connecting NOTIFY connectingChanged)
    Q_PROPERTY(bool authenticated READ authenticated NOTIFY authenticatedChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(bool uploadBooks READ uploadBooks WRITE setUploadBooks NOTIFY uploadBooksChanged)
    Q_PROPERTY(bool syncStatistics READ syncStatistics WRITE setSyncStatistics NOTIFY
                   syncStatisticsChanged)
    Q_PROPERTY(
        bool syncAudioBook READ syncAudioBook WRITE setSyncAudioBook NOTIFY syncAudioBookChanged)
    Q_PROPERTY(QString statisticsSyncMode READ statisticsSyncMode WRITE setStatisticsSyncMode NOTIFY
                   statisticsSyncModeChanged)
    Q_PROPERTY(bool statisticsEnabled READ statisticsEnabled NOTIFY statisticsEnabledChanged)
    Q_PROPERTY(bool sasayakiEnabled READ sasayakiEnabled NOTIFY sasayakiEnabledChanged)
    Q_PROPERTY(bool syncing READ syncing NOTIFY syncingChanged)
    Q_PROPERTY(QString syncError READ syncError NOTIFY syncErrorChanged)
    Q_PROPERTY(bool hasConflict READ hasConflict NOTIFY conflictChanged)
    Q_PROPERTY(QString conflictFolder READ conflictFolder NOTIFY conflictChanged)
    Q_PROPERTY(QString conflictTitle READ conflictTitle NOTIFY conflictChanged)
    // "reader" or "library"; empty without a conflict.
    Q_PROPERTY(QString conflictPlace READ conflictPlace NOTIFY conflictChanged)
    Q_PROPERTY(double conflictLocalProgress READ conflictLocalProgress NOTIFY conflictChanged)
    Q_PROPERTY(QDateTime conflictLocalDate READ conflictLocalDate NOTIFY conflictChanged)
    Q_PROPERTY(double conflictRemoteProgress READ conflictRemoteProgress NOTIFY conflictChanged)
    Q_PROPERTY(QDateTime conflictRemoteDate READ conflictRemoteDate NOTIFY conflictChanged)

   public:
    struct Config {
        std::string data_root;
        sync::GoogleDriveAuth::Config auth;
        QUrl drive_base;
        QTimeZone zone;
    };

    // No default constructor: QML would build its own singleton with it instead of
    // calling create(), and that copy would lack the browser opener from main().
    explicit SyncSettingsViewModel(Config config, QObject* parent = nullptr);
    ~SyncSettingsViewModel() override;
    static SyncSettingsViewModel* instance(sync::LoopbackAuthorization::BrowserOpener opener = {});
    static SyncSettingsViewModel* create(QQmlEngine*, QJSEngine*);
    static void set_instance_drive_base(QUrl base);
    bool has_credentials() const;
    bool enabled() const;
    QString syncMode() const;
    QString provider() const;
    bool autoSync() const;
    QString clientId() const;
    QString connectionStatus() const;
    bool connecting() const;
    bool authenticated() const;
    QString error() const;
    bool uploadBooks() const;
    bool syncStatistics() const;
    bool syncAudioBook() const;
    QString statisticsSyncMode() const;
    bool statisticsEnabled() const;
    bool sasayakiEnabled() const;
    bool syncing() const;
    QString syncError() const;
    bool hasConflict() const;
    QString conflictFolder() const;
    QString conflictTitle() const;
    QString conflictPlace() const;
    double conflictLocalProgress() const;
    QDateTime conflictLocalDate() const;
    double conflictRemoteProgress() const;
    QDateTime conflictRemoteDate() const;

    void setEnabled(bool value);
    void setSyncMode(QString value);
    void setAutoSync(bool value);
    void setClientId(QString value);
    void setUploadBooks(bool value);
    void setSyncStatistics(bool value);
    void setSyncAudioBook(bool value);
    void setStatisticsSyncMode(QString value);

    Q_INVOKABLE void signIn();
    Q_INVOKABLE void cancelSignIn();
    Q_INVOKABLE void signOut();
    Q_INVOKABLE void clearCache();
    Q_INVOKABLE void clearError();
    Q_INVOKABLE void clearSyncError();
    // direction is "", "import" or "export"; "" compares bookmarks.
    Q_INVOKABLE void syncBook(QString folder, QString direction = {});
    // One import-only sync for the book the reader just opened.
    Q_INVOKABLE void syncReaderOpen(const QString& folder);
    // Uploads the open book when the reader persisted a bookmark and Drive
    // did not move; runs after a sync that is still running.
    Q_INVOKABLE void syncReaderClose(const QString& folder, bool bookmarkEdited);
    // Relays of the reader's bookmark and playback writes; see Upload while
    // reading.
    Q_INVOKABLE void readerBookmarkSaved(const QString& folder);
    Q_INVOKABLE void readerPlaybackSaved(const QString& folder);
    void set_reader_upload_delay(std::chrono::milliseconds delay);
    // Whether a delay is running, and how long it has left (zero when none
    // runs).
    bool reader_upload_scheduled() const;
    std::chrono::milliseconds reader_upload_remaining() const;
    // Ends a running delay now, as if it had elapsed; nothing runs without
    // a pending upload.
    void run_reader_upload_now();
    // Answers to the pending progress conflict.
    Q_INVOKABLE void keepThisDevice();
    Q_INVOKABLE void useOtherDevice();
    Q_INVOKABLE void decideLater();

    sync::TtuSyncOptions ttu_options(bool import_only) const;
    bool auto_sync_enabled() const;

   signals:
    void credentialsChanged();
    void enabledChanged();
    void syncModeChanged();
    void providerChanged();
    void autoSyncChanged();
    void clientIdChanged();
    void connectionStatusChanged();
    void connectingChanged();
    void authenticatedChanged();
    void errorChanged();
    void uploadBooksChanged();
    void syncStatisticsChanged();
    void syncAudioBookChanged();
    void statisticsSyncModeChanged();
    void statisticsEnabledChanged();
    void sasayakiEnabledChanged();
    void syncingChanged();
    void syncErrorChanged();
    void syncFinished(int kind, QString title, int characterCount);
    void syncFailed(QString message);
    // The reader open sync finished; imported tells the page to reload the
    // bookmark, statistics and audiobook position.
    void readerSyncFinished(QString folder, bool imported);
    void conflictChanged();
    // A conflict answer finished; usedOtherDevice is true for useOtherDevice.
    void conflictResolved(QString folder, bool usedOtherDevice);

   private:
    bool refresh_provider();
    void resolve_conflict(bool use_other_device);
    void start_reader_open(const QString& folder);
    void start_reader_close(const QString& folder);
    // Clears the sync error, then loads the book and marks the model syncing;
    // sets the error and returns nullopt when not signed in or the book is
    // missing.
    std::optional<books::BookMetadata> begin_book_sync(const QString& folder);

    struct State;
    std::unique_ptr<State> state_;
};

}  // namespace niratan::viewmodels
