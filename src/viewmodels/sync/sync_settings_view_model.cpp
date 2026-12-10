// SPDX-License-Identifier: GPL-3.0-or-later

#include "sync_settings_view_model.h"

#include "services/settings/global_settings.h"
#include "services/storage/app_paths.h"
#include "services/sync/ttu_convert.h"
#include "services/sync/ttu_sync.h"

#include <QPointer>
#include <QQmlEngine>
#include <QTimer>

#include <deque>
#include <functional>
#include <utility>

namespace niratan::viewmodels {
namespace {

constexpr auto google_drive = "https://www.googleapis.com";

auto data_file(const std::string& root, std::string_view name) -> decltype(storage::data_root()) {
    if (root.empty()) {
        return {};
    }
    return storage::resolve_within(root, name).value_or(decltype(storage::data_root()){});
}

QUrl& instance_drive_base() {
    static QUrl base;
    return base;
}

}  // namespace

struct SyncSettingsViewModel::State {
    settings::GlobalSettings store;
    settings::SyncPreferences preferences;
    books::BookStorage books;
    sync::LoopbackAuthorization loopback;
    sync::GoogleDriveAuth auth;
    sync::DriveTransport transport;
    sync::TtuDrive drive;
    sync::TtuConverter converter;
    sync::TtuSync syncer;
    struct Conflict {
        QString folder;
        QString title;
        QString place;
        sync::TtuConflict values;
    };

    bool connecting = false;
    bool syncing = false;
    QString error;
    QString sync_error;
    std::optional<Conflict> conflict;
    // Upload while reading: the delay, the book with an upload pending (empty
    // when none) and whether a playback save is part of it, the book whose
    // reader question was put off, and the reader commands waiting for the
    // running sync.
    QTimer upload_timer;
    QString upload_folder;
    bool upload_playback = false;
    QString quiet_folder;
    std::deque<std::function<void()>> waiting;

    explicit State(Config config)
        : store(data_file(config.data_root, "settings.json")),
          preferences(store.sync_preferences()), books(config.data_root),
          auth(data_file(config.data_root, "settings.json"),
               data_file(config.data_root, "sync/credentials.json"), loopback,
               std::move(config.auth)),
          transport(
              config.drive_base.isEmpty() ? QUrl(google_drive) : config.drive_base,
              [this] {
                  std::string error;
                  auto token = auth.access_token(&error);
                  return sync::DriveToken{token.value_or(""), std::move(error)};
              },
              [this](auto done) {
                  auth.refresh([done = std::move(done)](auto token, auto error) {
                      done({token.value_or(""), error ? error->description() : std::string{}});
                  });
              }),
          drive(transport), converter(books),
          syncer(drive, books,
                 {[this](const auto& book, const auto& out) {
                      return converter.export_zip(book, out);
                  },
                  [this](const auto& zip, const auto& dest) {
                      return sync::TtuExportOutcome{.zip = converter.import_zip(zip, dest),
                                                    .error = std::nullopt};
                  }},
                 store.statistics_preferences().preferences.reset_minutes,
                 config.zone.isValid() ? config.zone : QTimeZone::systemTimeZone()) {}

    void set_error(SyncSettingsViewModel& view, QString value) {
        if (error != value) {
            error = std::move(value);
            emit view.errorChanged();
        }
    }

    void set_sync_error(SyncSettingsViewModel& view, QString value) {
        if (sync_error != value) {
            sync_error = std::move(value);
            emit view.syncErrorChanged();
        }
    }

    void set_conflict(SyncSettingsViewModel& view, std::optional<Conflict> value) {
        if (!conflict && !value) {
            return;
        }
        conflict = std::move(value);
        emit view.conflictChanged();
    }

    // A conflict result asks at `place`; any other result for the book whose
    // question is pending settles it.
    void take_result(SyncSettingsViewModel& view, const QString& folder,
                     const sync::TtuResult& result, const QString& place) {
        if (result.kind == sync::TtuResult::Kind::conflict && result.conflict) {
            set_conflict(
                view,
                Conflict{folder, QString::fromStdString(result.title), place, *result.conflict});
        } else if (conflict && conflict->folder == folder) {
            set_conflict(view, std::nullopt);
        }
    }

    // Runs `start` now, or in order once no sync runs.
    void when_idle(std::function<void()> start) {
        waiting.push_back(std::move(start));
        run_waiting();
    }

    void run_waiting() {
        while (!syncing && !waiting.empty()) {
            auto next = std::move(waiting.front());
            waiting.pop_front();
            next();
        }
    }

    // Ends the running sync; the waiting commands start after the caller has
    // reported its result.
    void finish_sync(SyncSettingsViewModel& view) {
        syncing = false;
        emit view.syncingChanged();
        if (!waiting.empty()) {
            QMetaObject::invokeMethod(&view, [this] { run_waiting(); }, Qt::QueuedConnection);
        }
    }

    // runAutoExport: sends the pending upload after the running sync, with
    // the close's push_only decision. Failures are swallowed; a conflict asks
    // in the reader unless its question there was put off.
    void upload_pending(SyncSettingsViewModel& view) {
        if (upload_folder.isEmpty()) {
            return;
        }
        if (syncing) {
            waiting.push_back([this, &view] { upload_pending(view); });
            return;
        }
        const auto folder = std::exchange(upload_folder, QString());
        upload_playback = false;
        auto book = books.load_metadata(folder.toStdString());
        if (!view.authenticated() || !book) {
            return;
        }
        syncing = true;
        emit view.syncingChanged();
        auto options = view.ttu_options(false);
        options.push_only = true;
        syncer.sync_book(
            std::move(*book), std::nullopt, options,
            [this, guard = QPointer(&view), folder](auto result, auto) {
                if (!guard) {
                    return;
                }
                finish_sync(*guard);
                if (result &&
                    (result->kind != sync::TtuResult::Kind::conflict || quiet_folder != folder)) {
                    take_result(*guard, folder, *result, QStringLiteral("reader"));
                }
            });
    }

    // scheduleAutoExport: marks the upload pending; a running delay is not
    // restarted.
    void schedule_upload(const QString& folder, bool playback) {
        upload_playback = playback || (upload_playback && upload_folder == folder);
        upload_folder = folder;
        if (!upload_timer.isActive()) {
            upload_timer.start();
        }
    }

    template <class T, class Write>
    bool save(SyncSettingsViewModel& view, T& field, T value, Write write) {
        if (field == value) {
            return false;
        }
        if (write(value) != settings::StoreError::none) {
            set_error(view, view.tr("Could not save sync settings"));
            return false;
        }
        field = std::move(value);
        return true;
    }

    void connection_changed(SyncSettingsViewModel& view, bool was_authenticated,
                            bool had_credentials, const QString& old_status) {
        if (had_credentials != view.has_credentials()) {
            emit view.credentialsChanged();
        }
        if (was_authenticated != view.authenticated()) {
            emit view.authenticatedChanged();
        }
        if (old_status != view.connectionStatus()) {
            emit view.connectionStatusChanged();
        }
    }
};

SyncSettingsViewModel::SyncSettingsViewModel(Config config, QObject* parent)
    : QObject(parent), state_(std::make_unique<State>(std::move(config))) {
    state_->upload_timer.setSingleShot(true);
    // A coarse timer this long rounds to whole seconds, hiding how much of the
    // delay is left.
    state_->upload_timer.setTimerType(Qt::PreciseTimer);
    state_->upload_timer.setInterval(std::chrono::seconds(30));
    connect(&state_->upload_timer, &QTimer::timeout, this,
            [this] { state_->upload_pending(*this); });
}

SyncSettingsViewModel::~SyncSettingsViewModel() = default;

SyncSettingsViewModel*
SyncSettingsViewModel::instance(sync::LoopbackAuthorization::BrowserOpener opener) {
    static auto* model = [&] {
        Config config{storage::data_root().string(), {}, instance_drive_base(), {}};
        config.auth.browser_opener = std::move(opener);
        return new SyncSettingsViewModel(std::move(config));
    }();
    return model;
}

SyncSettingsViewModel* SyncSettingsViewModel::create(QQmlEngine*, QJSEngine*) {
    auto* model = instance();
    QJSEngine::setObjectOwnership(model, QJSEngine::CppOwnership);
    return model;
}

bool SyncSettingsViewModel::has_credentials() const {
    return state_->auth.access_token().has_value();
}

bool SyncSettingsViewModel::enabled() const {
    return state_->preferences.enabled;
}

QString SyncSettingsViewModel::provider() const {
    return QString::fromLatin1(settings::sync_provider_id(state_->preferences.provider));
}

QString SyncSettingsViewModel::syncMode() const {
    return QString::fromLatin1(settings::sync_mode_id(state_->preferences.mode));
}

bool SyncSettingsViewModel::autoSync() const {
    return state_->preferences.auto_sync;
}

QString SyncSettingsViewModel::clientId() const {
    return QString::fromStdString(state_->preferences.google_client_id);
}

QString SyncSettingsViewModel::connectionStatus() const {
    return connecting()   ? tr("Connecting…")
        : authenticated() ? tr("Connected")
                          : tr("Not connected");
}

bool SyncSettingsViewModel::connecting() const {
    return state_->connecting;
}

bool SyncSettingsViewModel::authenticated() const {
    return state_->auth.is_authenticated();
}

QString SyncSettingsViewModel::error() const {
    return state_->error;
}

bool SyncSettingsViewModel::uploadBooks() const {
    return state_->preferences.upload_books;
}

bool SyncSettingsViewModel::syncStatistics() const {
    return state_->preferences.statistics_sync;
}

bool SyncSettingsViewModel::syncAudioBook() const {
    return state_->preferences.sasayaki_sync;
}

QString SyncSettingsViewModel::statisticsSyncMode() const {
    return QString::fromLatin1(statistics::sync_mode_id(state_->preferences.statistics_mode));
}

bool SyncSettingsViewModel::statisticsEnabled() const {
    return state_->store.statistics_preferences().preferences.enabled;
}

bool SyncSettingsViewModel::sasayakiEnabled() const {
    return state_->store.sasayaki_settings().enable;
}

bool SyncSettingsViewModel::syncing() const {
    return state_->syncing;
}

QString SyncSettingsViewModel::syncError() const {
    return state_->sync_error;
}

// Without an explicit syncProvider the store infers it from enableSync and
// googleClientId, so the cached value is re-read after either changes.
bool SyncSettingsViewModel::refresh_provider() {
    const auto provider = state_->store.sync_preferences().provider;
    if (provider == state_->preferences.provider) {
        return false;
    }
    state_->preferences.provider = provider;
    return true;
}

void SyncSettingsViewModel::setEnabled(bool value) {
    if (state_->save(*this, state_->preferences.enabled, value,
                     [this](bool v) { return state_->store.save_sync_enabled(v); })) {
        const auto provider_moved = refresh_provider();
        emit enabledChanged();
        if (provider_moved) {
            emit providerChanged();
        }
    }
}

void SyncSettingsViewModel::setSyncMode(QString value) {
    const auto mode =
        value == "Manual" ? settings::SyncMode::manual : settings::SyncMode::automatic;
    if (state_->save(*this, state_->preferences.mode, mode,
                     [this](auto v) { return state_->store.save_sync_mode(v); })) {
        emit syncModeChanged();
    }
}

void SyncSettingsViewModel::setAutoSync(bool value) {
    if (state_->save(*this, state_->preferences.auto_sync, value,
                     [this](bool v) { return state_->store.save_auto_sync(v); })) {
        emit autoSyncChanged();
    }
}

void SyncSettingsViewModel::setClientId(QString value) {
    const auto was_authenticated = authenticated();
    const auto had_credentials = has_credentials();
    const auto old_status = connectionStatus();
    if (state_->save(*this, state_->preferences.google_client_id, value.toStdString(),
                     [this](const auto& v) { return state_->store.save_google_client_id(v); })) {
        const auto provider_moved = refresh_provider();
        emit clientIdChanged();
        if (provider_moved) {
            emit providerChanged();
        }
        state_->connection_changed(*this, was_authenticated, had_credentials, old_status);
    }
}

void SyncSettingsViewModel::setUploadBooks(bool value) {
    if (state_->save(*this, state_->preferences.upload_books, value,
                     [this](bool v) { return state_->store.save_sync_upload_books(v); })) {
        emit uploadBooksChanged();
    }
}

void SyncSettingsViewModel::setSyncStatistics(bool value) {
    if (state_->save(*this, state_->preferences.statistics_sync, value,
                     [this](bool v) { return state_->store.save_statistics_enable_sync(v); })) {
        emit syncStatisticsChanged();
    }
}

void SyncSettingsViewModel::setSyncAudioBook(bool value) {
    if (state_->save(*this, state_->preferences.sasayaki_sync, value,
                     [this](bool v) { return state_->store.save_sasayaki_enable_sync(v); })) {
        emit syncAudioBookChanged();
    }
}

void SyncSettingsViewModel::setStatisticsSyncMode(QString value) {
    const auto mode = value == QStringLiteral("Replace") ? statistics::StatisticsSyncMode::replace
                                                         : statistics::StatisticsSyncMode::merge;
    if (state_->save(*this, state_->preferences.statistics_mode, mode,
                     [this](auto v) { return state_->store.save_statistics_sync_mode(v); })) {
        emit statisticsSyncModeChanged();
    }
}

void SyncSettingsViewModel::syncReaderOpen(const QString& folder) {
    if (state_->quiet_folder == folder) {
        state_->quiet_folder.clear();
    }
    if (auto_sync_enabled()) {
        state_->when_idle([this, folder] { start_reader_open(folder); });
    }
}

void SyncSettingsViewModel::start_reader_open(const QString& folder) {
    clearSyncError();
    if (!authenticated()) {
        state_->set_sync_error(*this, tr("Not authenticated\nPlease sign in"));
        return;
    }
    auto book = state_->books.load_metadata(folder.toStdString());
    if (!book) {
        state_->set_sync_error(*this, tr("Book not found"));
        return;
    }
    state_->syncing = true;
    emit syncingChanged();
    state_->syncer.sync_book(
        std::move(*book), std::nullopt, ttu_options(true),
        [this, guard = QPointer(this), folder](auto result, auto failure) {
            if (!guard) {
                return;
            }
            state_->finish_sync(*this);
            if (result) {
                state_->take_result(*this, folder, *result, QStringLiteral("reader"));
                emit readerSyncFinished(folder, result->kind == sync::TtuResult::Kind::imported);
            } else {
                state_->set_sync_error(
                    *this,
                    QString::fromStdString(
                        failure.value_or(sync::GoogleDriveError{}).description()));
            }
        });
}

void SyncSettingsViewModel::syncReaderClose(const QString& folder, bool bookmarkEdited) {
    // The open book's question outlives its window: it moves to the main window.
    if (state_->conflict && state_->conflict->folder == folder &&
        state_->conflict->place == QStringLiteral("reader")) {
        auto moved = *state_->conflict;
        moved.place = QStringLiteral("library");
        state_->set_conflict(*this, std::move(moved));
    }
    if (state_->quiet_folder == folder) {
        state_->quiet_folder.clear();
    }
    // flushAutoSync: the close takes over the pending upload. The reader
    // saves its bookmark again on every close, so only a pending playback
    // save makes a close without a bookmark edit send.
    bool listened = false;
    if (state_->upload_folder == folder) {
        listened = state_->upload_playback;
        state_->upload_timer.stop();
        state_->upload_folder.clear();
        state_->upload_playback = false;
    }
    if (auto_sync_enabled() && (bookmarkEdited || listened)) {
        state_->when_idle([this, folder] { start_reader_close(folder); });
    }
}

void SyncSettingsViewModel::start_reader_close(const QString& folder) {
    clearSyncError();
    if (!authenticated()) {
        state_->set_sync_error(*this, tr("Not authenticated\nPlease sign in"));
        return;
    }
    auto book = state_->books.load_metadata(folder.toStdString());
    if (!book) {
        state_->set_sync_error(*this, tr("Book not found"));
        return;
    }
    state_->syncing = true;
    emit syncingChanged();
    auto options = ttu_options(false);
    options.push_only = true;
    state_->syncer.sync_book(
        std::move(*book), std::nullopt, options,
        [this, guard = QPointer(this), folder](auto result, auto failure) {
            if (!guard) {
                return;
            }
            state_->finish_sync(*this);
            if (result) {
                state_->take_result(*this, folder, *result, QStringLiteral("library"));
            } else {
                state_->set_sync_error(
                    *this,
                    QString::fromStdString(
                        failure.value_or(sync::GoogleDriveError{}).description()));
            }
        });
}

void SyncSettingsViewModel::signIn() {
    if (connecting()) {
        const sync::AuthError failure{sync::AuthErrorKind::already_in_progress};
        state_->set_error(*this, QString::fromStdString(failure.description()));
        return;
    }
    clearError();
    const auto was_authenticated = authenticated();
    const auto had_credentials = has_credentials();
    state_->connecting = true;
    emit connectingChanged();
    emit connectionStatusChanged();
    state_->auth.authenticate(
        [this, guard = QPointer(this), was_authenticated, had_credentials](auto failure) {
            if (!guard) {
                return;
            }
            const auto old_status = connectionStatus();
            state_->connecting = false;
            emit connectingChanged();
            if (!failure) {
                state_->drive.clear_cache();
            }
            state_->connection_changed(*this, was_authenticated, had_credentials, old_status);
            if (failure && failure->kind != sync::AuthErrorKind::cancelled) {
                state_->set_error(*this, QString::fromStdString(failure->description()));
            }
        });
}

void SyncSettingsViewModel::cancelSignIn() {
    state_->auth.cancel_authentication();
}

void SyncSettingsViewModel::signOut() {
    const auto was_authenticated = authenticated();
    const auto had_credentials = has_credentials();
    const auto old_status = connectionStatus();
    const auto was_connecting = connecting();
    clearCache();
    state_->auth.sign_out();
    clearError();
    if (!was_connecting) {
        state_->connection_changed(*this, was_authenticated, had_credentials, old_status);
    }
}

void SyncSettingsViewModel::clearCache() {
    state_->drive.clear_cache();
}

void SyncSettingsViewModel::clearError() {
    state_->set_error(*this, {});
}

void SyncSettingsViewModel::clearSyncError() {
    state_->set_sync_error(*this, {});
}

void SyncSettingsViewModel::syncBook(QString folder, QString direction) {
    if (syncing()) {
        return;
    }
    clearSyncError();
    if (!authenticated()) {
        state_->set_sync_error(*this, tr("Not authenticated\nPlease sign in"));
        return;
    }
    auto book = state_->books.load_metadata(folder.toStdString());
    if (!book) {
        state_->set_sync_error(*this, tr("Book not found"));
        return;
    }
    std::optional<sync::SyncDirection> forced;
    if (direction == QStringLiteral("import")) {
        forced = sync::SyncDirection::import_from_ttu;
    } else if (direction == QStringLiteral("export")) {
        forced = sync::SyncDirection::export_to_ttu;
    }
    state_->syncing = true;
    emit syncingChanged();
    state_->syncer.sync_book(std::move(*book), forced, ttu_options(false),
                             [this, guard = QPointer(this), folder](auto result, auto failure) {
                                 if (!guard) {
                                     return;
                                 }
                                 state_->finish_sync(*this);
                                 if (result) {
                                     state_->take_result(*this, folder, *result,
                                                         QStringLiteral("library"));
                                     emit syncFinished(int(result->kind),
                                                       QString::fromStdString(result->title),
                                                       result->character_count);
                                 } else {
                                     const auto message = QString::fromStdString(
                                         failure.value_or(sync::GoogleDriveError{}).description());
                                     state_->set_sync_error(*this, message);
                                     emit syncFailed(message);
                                 }
                             });
}

sync::TtuSyncOptions SyncSettingsViewModel::ttu_options(bool import_only) const {
    return {enabled() && uploadBooks(),
            enabled() && syncStatistics(),
            state_->preferences.statistics_mode,
            sasayakiEnabled() && syncAudioBook(),
            import_only,
            false};
}

bool SyncSettingsViewModel::auto_sync_enabled() const {
    return enabled() && autoSync() && state_->preferences.provider == settings::SyncProvider::ttu;
}

void SyncSettingsViewModel::set_instance_drive_base(QUrl base) {
    instance_drive_base() = std::move(base);
}

bool SyncSettingsViewModel::hasConflict() const {
    return state_->conflict.has_value();
}

QString SyncSettingsViewModel::conflictFolder() const {
    return state_->conflict ? state_->conflict->folder : QString();
}

QString SyncSettingsViewModel::conflictTitle() const {
    return state_->conflict ? state_->conflict->title : QString();
}

QString SyncSettingsViewModel::conflictPlace() const {
    return state_->conflict ? state_->conflict->place : QString();
}

double SyncSettingsViewModel::conflictLocalProgress() const {
    return state_->conflict ? state_->conflict->values.local_progress : 0.0;
}

QDateTime SyncSettingsViewModel::conflictLocalDate() const {
    return state_->conflict ? QDateTime::fromMSecsSinceEpoch(state_->conflict->values.local_ms)
                            : QDateTime();
}

double SyncSettingsViewModel::conflictRemoteProgress() const {
    return state_->conflict ? state_->conflict->values.remote_progress : 0.0;
}

QDateTime SyncSettingsViewModel::conflictRemoteDate() const {
    return state_->conflict ? QDateTime::fromMSecsSinceEpoch(state_->conflict->values.remote_ms)
                            : QDateTime();
}

void SyncSettingsViewModel::readerBookmarkSaved(const QString& folder) {
    if (auto_sync_enabled()) {
        state_->schedule_upload(folder, false);
    }
}

void SyncSettingsViewModel::readerPlaybackSaved(const QString& folder) {
    if (auto_sync_enabled() && sasayakiEnabled() && syncAudioBook()) {
        state_->schedule_upload(folder, true);
    }
}

void SyncSettingsViewModel::set_reader_upload_delay(std::chrono::milliseconds delay) {
    state_->upload_timer.setInterval(delay);
}

bool SyncSettingsViewModel::reader_upload_scheduled() const {
    return state_->upload_timer.isActive();
}

std::chrono::milliseconds SyncSettingsViewModel::reader_upload_remaining() const {
    return state_->upload_timer.isActive() ? state_->upload_timer.remainingTimeAsDuration()
                                           : std::chrono::milliseconds{};
}

void SyncSettingsViewModel::run_reader_upload_now() {
    if (state_->upload_timer.isActive()) {
        state_->upload_timer.stop();
        state_->upload_pending(*this);
    }
}

void SyncSettingsViewModel::keepThisDevice() {
    resolve_conflict(false);
}

void SyncSettingsViewModel::useOtherDevice() {
    resolve_conflict(true);
}

void SyncSettingsViewModel::decideLater() {
    if (state_->conflict && state_->conflict->place == QStringLiteral("reader")) {
        state_->quiet_folder = state_->conflict->folder;
    }
    state_->set_conflict(*this, std::nullopt);
}

// Both answers are the forced sync the manual Import and Export entries run;
// the question closes as soon as the answer starts.
void SyncSettingsViewModel::resolve_conflict(bool use_other_device) {
    if (!state_->conflict || syncing()) {
        return;
    }
    const auto folder = state_->conflict->folder;
    state_->set_conflict(*this, std::nullopt);
    clearSyncError();
    if (!authenticated()) {
        state_->set_sync_error(*this, tr("Not authenticated\nPlease sign in"));
        return;
    }
    auto book = state_->books.load_metadata(folder.toStdString());
    if (!book) {
        state_->set_sync_error(*this, tr("Book not found"));
        return;
    }
    state_->syncing = true;
    emit syncingChanged();
    const auto direction = use_other_device ? sync::SyncDirection::import_from_ttu
                                            : sync::SyncDirection::export_to_ttu;
    state_->syncer.sync_book(
        std::move(*book), direction, ttu_options(false),
        [this, guard = QPointer(this), folder, use_other_device](auto result, auto failure) {
            if (!guard) {
                return;
            }
            state_->finish_sync(*this);
            if (!result) {
                state_->set_sync_error(
                    *this,
                    QString::fromStdString(
                        failure.value_or(sync::GoogleDriveError{}).description()));
                return;
            }
            if (use_other_device) {
                emit readerSyncFinished(folder, result->kind == sync::TtuResult::Kind::imported);
            }
            emit conflictResolved(folder, use_other_device);
        });
}

}  // namespace niratan::viewmodels
