// SPDX-License-Identifier: GPL-3.0-or-later
//
// The state SyncSettingsViewModel's two source files share, and the helpers
// it is built with. Module-private: nothing outside src/viewmodels/sync
// includes it.

#pragma once

#include "sync_settings_view_model.h"

#include "services/books/book_storage.h"
#include "services/settings/global_settings.h"
#include "services/storage/app_paths.h"
#include "services/sync/ttu_convert.h"
#include "services/sync/ttu_sync.h"

#include <QPointer>
#include <QString>
#include <QTimer>

#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace niratan::viewmodels {
namespace sync_settings {

constexpr auto google_drive = "https://www.googleapis.com";

inline auto data_file(const std::string& root, std::string_view name)
    -> decltype(storage::data_root()) {
    if (root.empty()) {
        return {};
    }
    return storage::resolve_within(root, name).value_or(decltype(storage::data_root()){});
}

}  // namespace sync_settings

using sync_settings::data_file;
using sync_settings::google_drive;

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

}  // namespace niratan::viewmodels
