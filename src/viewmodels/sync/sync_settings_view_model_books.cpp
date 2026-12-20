// SPDX-License-Identifier: GPL-3.0-or-later
//
// The book sync half of SyncSettingsViewModel: reader open and close, the
// manual book sync, the upload while reading and the conflict question. The
// settings, provider and sign-in half is in sync_settings_view_model.cpp.

#include "sync_settings_view_model.h"

#include "services/sync/ttu_sync.h"
#include "sync_settings_view_model_state.h"

#include <QPointer>
#include <QTimer>

#include <chrono>
#include <optional>
#include <utility>

namespace niratan::viewmodels {
namespace {

QString failure_text(const std::optional<sync::GoogleDriveError>& failure) {
    return QString::fromStdString(failure.value_or(sync::GoogleDriveError{}).description());
}

}  // namespace

void SyncSettingsViewModel::syncReaderOpen(const QString& folder) {
    if (state_->quiet_folder == folder) {
        state_->quiet_folder.clear();
    }
    if (auto_sync_enabled()) {
        state_->when_idle([this, folder] { start_reader_open(folder); });
    }
}

std::optional<books::BookMetadata> SyncSettingsViewModel::begin_book_sync(const QString& folder) {
    clearSyncError();
    if (!authenticated()) {
        state_->set_sync_error(*this, tr("Not authenticated\nPlease sign in"));
        return std::nullopt;
    }
    auto book = state_->books.load_metadata(folder.toStdString());
    if (!book) {
        state_->set_sync_error(*this, tr("Book not found"));
        return std::nullopt;
    }
    state_->syncing = true;
    emit syncingChanged();
    return book;
}

void SyncSettingsViewModel::start_reader_open(const QString& folder) {
    auto book = begin_book_sync(folder);
    if (!book) {
        return;
    }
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
                state_->set_sync_error(*this, failure_text(failure));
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
    auto book = begin_book_sync(folder);
    if (!book) {
        return;
    }
    auto options = ttu_options(false);
    options.push_only = true;
    state_->syncer.sync_book(std::move(*book), std::nullopt, options,
                             [this, guard = QPointer(this), folder](auto result, auto failure) {
                                 if (!guard) {
                                     return;
                                 }
                                 state_->finish_sync(*this);
                                 if (result) {
                                     state_->take_result(*this, folder, *result,
                                                         QStringLiteral("library"));
                                 } else {
                                     state_->set_sync_error(*this, failure_text(failure));
                                 }
                             });
}

void SyncSettingsViewModel::syncBook(QString folder, QString direction) {
    if (syncing()) {
        return;
    }
    auto book = begin_book_sync(folder);
    if (!book) {
        return;
    }
    std::optional<sync::SyncDirection> forced;
    if (direction == QStringLiteral("import")) {
        forced = sync::SyncDirection::import_from_ttu;
    } else if (direction == QStringLiteral("export")) {
        forced = sync::SyncDirection::export_to_ttu;
    }
    state_->syncer.sync_book(
        std::move(*book), forced, ttu_options(false),
        [this, guard = QPointer(this), folder](auto result, auto failure) {
            if (!guard) {
                return;
            }
            state_->finish_sync(*this);
            if (result) {
                state_->take_result(*this, folder, *result, QStringLiteral("library"));
                emit syncFinished(int(result->kind), QString::fromStdString(result->title),
                                  result->character_count);
            } else {
                const auto message = failure_text(failure);
                state_->set_sync_error(*this, message);
                emit syncFailed(message);
            }
        });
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
    auto book = begin_book_sync(folder);
    if (!book) {
        return;
    }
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
                state_->set_sync_error(*this, failure_text(failure));
                return;
            }
            if (use_other_device) {
                emit readerSyncFinished(folder, result->kind == sync::TtuResult::Kind::imported);
            }
            emit conflictResolved(folder, use_other_device);
        });
}

}  // namespace niratan::viewmodels
