// SPDX-License-Identifier: GPL-3.0-or-later

#include "sync_settings_view_model.h"

#include "services/settings/global_settings.h"
#include "services/storage/app_paths.h"
#include "services/sync/ttu_sync.h"
#include "sync_settings_view_model_state.h"

#include <QPointer>
#include <QQmlEngine>
#include <QTimer>

#include <utility>

namespace niratan::viewmodels {
namespace {

QUrl& instance_drive_base() {
    static QUrl base;
    return base;
}

}  // namespace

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

}  // namespace niratan::viewmodels
