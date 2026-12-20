// SPDX-License-Identifier: GPL-3.0-or-later

#include "ttu_sync.h"

#include "models/sasayaki/sasayaki.h"

#include "services/statistics/statistics_storage.h"
#include "ttu_baseline.h"
#include "ttu_sync_sidecars.h"

#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QTemporaryDir>

#include <utility>

namespace niratan::sync {
namespace {

using detail::Batch;
using detail::Error;
using detail::import_audio;
using detail::import_progress;
using detail::reference_seconds;
using detail::RemoteSidecars;
using detail::Rows;
template <typename T> using ResultCallback = TtuDrive::ResultCallback<T>;

GoogleDriveError unavailable(std::string message) {
    return {GoogleDriveErrorKind::unavailable, std::move(message), {}};
}

std::optional<std::string> file_id(const std::optional<DriveFile>& file) {
    return file ? std::optional{file->id} : std::nullopt;
}

std::optional<std::int64_t> playback_mtime(const std::filesystem::path& root) {
    const QFileInfo info(QString::fromStdString((root / "sasayaki_playback.json").string()));
    const auto modified = info.lastModified();
    return modified.isValid() ? std::optional<std::int64_t>{modified.toMSecsSinceEpoch()}
                              : std::nullopt;
}

struct SyncRun {
    books::BookMetadata book;
    std::optional<SyncDirection> requested_direction;
    TtuSyncOptions options;
    ResultCallback<TtuResult> callback;
    bool can_retry = true;
    std::string folder;
    std::filesystem::path root;
    std::optional<books::Bookmark> bookmark;
    std::optional<TtuBaseline> baseline;
    DriveSyncFiles files = DriveSyncFiles({});
    Rows local_stats;
    std::optional<sasayaki::SasayakiPlaybackData> local_playback;
};

struct ImportRun {
    DriveSyncFiles files;
    ResultCallback<std::filesystem::path> callback;
    std::optional<std::filesystem::path> root;
    RemoteSidecars remote;
    Batch<2> batch;
};

}  // namespace

struct TtuSync::State {
    QPointer<TtuSync> owner;
    TtuDrive& drive;
    books::BookStorage& storage;
    BookDataConverter converter;
    int reset_minutes;
    QTimeZone zone;

    using Run = std::shared_ptr<SyncRun>;
    using Import = std::shared_ptr<ImportRun>;

    void complete(const Run& run, TtuResult::Kind kind, int characters = 0) {
        const auto title =
            kind == TtuResult::Kind::skipped ? std::string{} : run->book.display_title();
        run->callback(TtuResult{kind, title, characters}, std::nullopt);
    }

    void fail(const Run& run, Error error) {
        if (error && error->is_stale_cache_error() && std::exchange(run->can_retry, false)) {
            drive.clear_cache();
            start(run);
        } else {
            run->callback(std::nullopt, error.value_or(GoogleDriveError{}));
        }
    }

    TtuDrive::CoverProvider cover(const Run& run) {
        if (!run->book.cover) {
            return {};
        }
        return {[this, guard = owner, run]() -> std::optional<QByteArray> {
            if (!guard) {
                return std::nullopt;
            }
            const auto path = storage.cover_path(run->book);
            if (!path) {
                return std::nullopt;
            }
            QFile file(QString::fromStdString(path->string()));
            if (!file.open(QIODevice::ReadOnly)) {
                return std::nullopt;
            }
            auto bytes = file.readAll();
            return file.error() == QFileDevice::NoError ? std::optional{std::move(bytes)}
                                                        : std::nullopt;
        }};
    }

    void start(const Run& run) {
        drive.find_root_folder([this, guard = owner, run](auto root, auto error) {
            if (!guard) {
                return;
            }
            if (!root) {
                fail(run, std::move(error));
                return;
            }
            drive.ensure_book_folder(run->book.title, *root, cover(run),
                                     [this, guard, run](auto folder, auto failure) {
                                         if (!guard) {
                                             return;
                                         }
                                         if (!folder) {
                                             fail(run, std::move(failure));
                                             return;
                                         }
                                         list_book(run, std::move(*folder));
                                     });
        });
    }

    void list_book(const Run& run, std::string folder) {
        const auto root = storage.book_directory(run->book.folder);
        if (!root) {
            fail(run, unavailable("Invalid book directory"));
            return;
        }
        run->root = *root;
        run->folder = std::move(folder);
        run->bookmark = storage.load_bookmark(run->book.folder);
        run->baseline = load_ttu_baseline(storage, run->book.folder);
        drive.list_sync_files(run->folder, [this, guard = owner, run](auto files, auto error) {
            if (!guard) {
                return;
            }
            if (!files) {
                fail(run, std::move(error));
                return;
            }
            run->files = std::move(*files);
            if (run->options.sync_book_data && !run->options.import_only &&
                run->requested_direction != SyncDirection::import_from_ttu &&
                !run->files.book_data && converter.export_zip) {
                export_book_data(run);
            } else {
                decide(run);
            }
        });
    }

    void export_book_data(const Run& run) {
        const auto temporary = std::make_shared<QTemporaryDir>();
        if (!temporary->isValid()) {
            fail(run, unavailable("Could not create a temporary directory for book data"));
            return;
        }
        const TtuExportOutcome converted =
            converter.export_zip(run->root, temporary->path().toStdString());
        if (converted.error) {
            fail(run, unavailable(*converted.error));
            return;
        }
        if (!converted.zip) {
            decide(run);
            return;
        }
        drive.upload_book_data(run->folder, *converted.zip,
                               [this, guard = owner, run, temporary](Error error) {
                                   temporary->remove();
                                   if (guard) {
                                       if (error) {
                                           fail(run, std::move(error));
                                       } else {
                                           decide(run);
                                       }
                                   }
                               });
    }

    // A requested direction is the user's choice; otherwise resolve_progress
    // decides, reading the progress file only when both sides moved.
    void decide(const Run& run) {
        if (run->requested_direction) {
            proceed(run, *run->requested_direction);
            return;
        }
        const auto action =
            resolve_progress(run->bookmark, run->files.progress, run->baseline, std::nullopt);
        if (action != ProgressAction::conflict) {
            proceed(run, direction_for(action));
            return;
        }
        drive.get_progress_file(
            run->files.progress->id, [this, guard = owner, run](auto progress, auto error) {
                if (!guard) {
                    return;
                }
                if (!progress) {
                    fail(run, std::move(error));
                    return;
                }
                const auto checked = resolve_progress(run->bookmark, run->files.progress,
                                                      run->baseline, progress->explored_char_count);
                if (checked == ProgressAction::conflict) {
                    report_conflict(run, *progress);
                } else {
                    proceed(run, direction_for(checked));
                }
            });
    }

    static SyncDirection direction_for(ProgressAction action) {
        return action == ProgressAction::pull ? SyncDirection::import_from_ttu
            : action == ProgressAction::push  ? SyncDirection::export_to_ttu
                                              : SyncDirection::synced;
    }

    static std::optional<std::int64_t> remote_milliseconds(const Run& run) {
        return run->files.progress ? parse_progress_timestamp(run->files.progress->name)
                                   : std::nullopt;
    }

    // Nothing is written; the result carries both positions for the prompt.
    void report_conflict(const Run& run, const TtuProgress& remote) {
        const auto info = storage.load_book_info(run->book.folder);
        const auto& local = *run->bookmark;
        const TtuConflict conflict{info && info->character_count > 0
                                       ? static_cast<double>(local.character_count) /
                                           info->character_count
                                       : 0.0,
                                   bookmark_milliseconds(local).value_or(0), remote.progress,
                                   remote_milliseconds(run).value_or(0)};
        run->callback(TtuResult{TtuResult::Kind::conflict, run->book.display_title(), 0, conflict},
                      std::nullopt);
    }

    void record_synced(const Run& run) {
        const auto local = run->bookmark ? bookmark_milliseconds(*run->bookmark) : std::nullopt;
        const auto remote = remote_milliseconds(run);
        if (local && remote) {
            save_ttu_baseline(storage, run->book.folder, {*local, *remote});
        }
    }

    // The bookmark an import just saved, paired with the progress file's date.
    void record_import(std::string_view folder, const std::optional<DriveFile>& file) {
        const auto saved = storage.load_bookmark(folder);
        const auto local = saved ? bookmark_milliseconds(*saved) : std::nullopt;
        const auto remote = file ? parse_progress_timestamp(file->name) : std::nullopt;
        if (local && remote) {
            save_ttu_baseline(storage, folder, {*local, *remote});
        }
    }

    void proceed(const Run& run, SyncDirection direction) {
        using enum SyncDirection;
        if (direction == synced) {
            record_synced(run);
            if (run->options.import_only && run->options.sync_audio_book &&
                should_import_audio_book(run->files.audio_book, playback_mtime(run->root))) {
                import_newer_audio(run);
            } else if (run->options.push_only && run->bookmark &&
                       (run->options.sync_stats || run->options.sync_audio_book)) {
                transfer(run, synced);
            } else {
                complete(run, TtuResult::Kind::synced);
            }
        } else if ((run->options.import_only && direction != import_from_ttu) ||
                   (run->options.push_only && direction == import_from_ttu)) {
            complete(run, TtuResult::Kind::skipped);
        } else {
            transfer(run, direction);
        }
    }

    // Reads the remote sidecars, then imports, exports, or (synced) sends the
    // statistics and a newer audiobook position without progress.
    void transfer(const Run& run, SyncDirection direction) {
        run->local_stats = run->options.sync_stats
            ? statistics::load_statistics(run->root, reset_minutes, zone).daily
            : Rows{};
        run->local_playback = run->options.sync_audio_book
            ? storage.load_sasayaki_playback(run->book.folder)
            : std::nullopt;
        const bool read_audio = run->options.sync_audio_book && direction != SyncDirection::synced;
        detail::read_remote(drive, run->files, run->options.sync_stats, read_audio,
                            [this, guard = owner, run, direction](RemoteSidecars remote) {
                                if (guard) {
                                    if (auto error = remote.reads.failure()) {
                                        fail(run, std::move(error));
                                    } else if (direction == SyncDirection::import_from_ttu) {
                                        apply_import(run, remote);
                                    } else {
                                        export_sidecars(run, remote,
                                                        direction == SyncDirection::export_to_ttu);
                                    }
                                }
                            });
    }

    // The local playback file is newer than Drive's audioBook file, or Drive
    // has none.
    bool local_audio_newer(const Run& run) const {
        const auto local = playback_mtime(run->root);
        const auto remote = run->files.audio_book
            ? parse_audio_book_timestamp(run->files.audio_book->name)
            : std::nullopt;
        return local && (!remote || *local > *remote);
    }

    void import_newer_audio(const Run& run) {
        drive.get_audio_book_file(
            run->files.audio_book->id, [this, guard = owner, run](auto audio, auto error) {
                if (!guard) {
                    return;
                }
                if (error) {
                    fail(run, std::move(error));
                } else if (audio) {
                    import_audio(storage, run->book.folder, *audio);
                    complete(run, TtuResult::Kind::imported,
                             run->bookmark ? run->bookmark->character_count : 0);
                } else {
                    complete(run, TtuResult::Kind::synced);
                }
            });
    }

    void apply_import(const Run& run, const RemoteSidecars& remote) {
        // A pull, chosen or requested, imports nothing when the reader saved
        // a page while Drive was read; that page is uploaded later.
        const bool chosen = !run->requested_direction;
        if (!remote.progress || storage.load_bookmark(run->book.folder) != run->bookmark) {
            complete(run, TtuResult::Kind::skipped);
            return;
        }
        if (import_progress(storage, run->book.folder, *remote.progress)) {
            record_import(run->book.folder, run->files.progress);
        }
        // A pull the decision chose keeps what this device has not uploaded
        // yet: its statistics days merge, and its listening position stays
        // unless Drive's is newer. A requested import takes Drive's side.
        if (remote.stats && !remote.stats->empty()) {
            statistics::import_daily_statistics(run->root, *remote.stats,
                                                chosen ? statistics::StatisticsSyncMode::merge
                                                       : run->options.stats_mode,
                                                reset_minutes, zone);
        }
        if (remote.audio &&
            (!chosen ||
             should_import_audio_book(run->files.audio_book, playback_mtime(run->root)))) {
            import_audio(storage, run->book.folder, *remote.audio);
        }
        complete(run, TtuResult::Kind::imported, remote.progress->explored_char_count);
    }

    void export_progress(const Run& run, const RemoteSidecars& remote,
                         TtuDrive::ErrorCallback then) {
        auto bookmark = *run->bookmark;
        const auto info = storage.load_book_info(run->book.folder);
        const auto ms = bookmark_milliseconds(bookmark);
        if (!info || !ms) {
            then(std::nullopt);
            return;
        }
        const auto stamp = push_timestamp(*ms, remote_milliseconds(run));
        const TtuProgress progress{
            remote.progress ? remote.progress->data_id : 0, bookmark.character_count,
            info->character_count > 0
                ? static_cast<double>(bookmark.character_count) / info->character_count
                : 0.0,
            stamp};
        bookmark.last_modified = reference_seconds(stamp);
        drive.update_progress_file(run->folder, file_id(run->files.progress), progress,
                                   [this, guard = owner, run, bookmark, local_ms = *ms, stamp,
                                    then = std::move(then)](Error error) {
                                       if (guard) {
                                           if (!error) {
                                               record_export(run, bookmark, local_ms, stamp);
                                           }
                                           then(std::move(error));
                                       }
                                   });
    }

    // The uploaded position takes Drive's date only while it is still the
    // stored one. A page the reader saved during the upload stays, and the
    // baseline pairs the uploaded date with Drive's, so the next sync sees
    // only the local side moved and pushes that page.
    void record_export(const Run& run, const books::Bookmark& stamped, std::int64_t local_ms,
                       std::int64_t stamp) {
        const auto& folder = run->book.folder;
        const auto current = storage.load_bookmark(folder);
        if (current == run->bookmark) {
            if (storage.save_bookmark(folder, stamped)) {
                save_ttu_baseline(storage, folder, {stamp, stamp});
            }
        } else if (current) {
            save_ttu_baseline(storage, folder, {local_ms, stamp});
        }
    }

    // With `progress` false (an unmoved push_only sync) the progress file is
    // left alone, the audiobook goes only when the local one is newer, and
    // the result is synced.
    void export_sidecars(const Run& run, const RemoteSidecars& remote, bool progress) {
        if (!run->bookmark) {
            complete(run, TtuResult::Kind::skipped);
            return;
        }
        const auto batch = std::make_shared<Batch<3>>();
        const auto then = [this, guard = owner, run, batch, progress](std::size_t index,
                                                                      Error error) {
            if (guard && batch->finished(index, std::move(error))) {
                if (auto failure = batch->failure()) {
                    fail(run, std::move(failure));
                } else if (progress) {
                    complete(run, TtuResult::Kind::exported, run->bookmark->character_count);
                } else {
                    complete(run, TtuResult::Kind::synced);
                }
            }
        };
        auto stats = run->options.sync_stats
            ? merge_statistics(remote.stats.value_or(Rows{}), run->local_stats,
                               run->options.stats_mode)
            : Rows{};
        if (progress) {
            export_progress(run, remote, [then](Error error) { then(0, std::move(error)); });
        } else {
            then(0, {});
        }
        if (!stats.empty()) {
            drive.update_stats_file(run->folder, file_id(run->files.statistics), std::move(stats),
                                    [then](Error error) { then(1, std::move(error)); });
        } else {
            then(1, {});
        }
        if (run->local_playback && (progress || local_audio_newer(run))) {
            auto value = TtuAudioBook{run->book.title, run->local_playback->last_position,
                                      statistics::current_time_milliseconds()};
            drive.update_audio_book_file(run->folder, file_id(run->files.audio_book),
                                         std::move(value),
                                         [then](Error error) { then(2, std::move(error)); });
        } else {
            then(2, {});
        }
    }

    Error extract(const Import& run, const QByteArray& bytes) {
        QTemporaryDir temporary;
        if (!temporary.isValid()) {
            return unavailable("Could not create a temporary directory for book data");
        }
        const auto path = temporary.filePath(QStringLiteral("bookdata.zip"));
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() ||
            !file.flush()) {
            return unavailable("Could not stage the downloaded book data");
        }
        file.close();
        const auto books_dir = storage.books_directory();
        std::error_code error;
        std::filesystem::create_directories(books_dir, error);
        if (error) {
            return unavailable(error.message());
        }
        const TtuExportOutcome converted = converter.import_zip(path.toStdString(), books_dir);
        if (converted.error) {
            return unavailable(*converted.error);
        }
        run->root = converted.zip;
        if (!run->root) {
            return unavailable("Could not convert the downloaded book data");
        }
        return std::nullopt;
    }

    void finish_import(const Import& run, std::size_t index, Error error) {
        if (!run->batch.finished(index, std::move(error))) {
            return;
        }
        if (auto failure = run->batch.failure()) {
            run->callback(std::nullopt, std::move(failure));
            return;
        }
        const auto folder = run->root->lexically_relative(storage.books_directory()).string();
        if (storage.book_directory(folder) != run->root) {
            run->callback(std::nullopt, unavailable("Invalid converted book directory"));
            return;
        }
        const auto& failures = run->remote.reads.errors;
        if (failures[0]) {
            run->callback(std::nullopt, failures[0]);
            return;
        }
        if (run->remote.progress && import_progress(storage, folder, *run->remote.progress)) {
            record_import(folder, run->files.progress);
        }
        if (failures[1]) {
            run->callback(std::nullopt, failures[1]);
            return;
        }
        if (run->remote.stats && !run->remote.stats->empty()) {
            std::string reason;
            if (!statistics::import_daily_statistics(
                    *run->root, *run->remote.stats, statistics::StatisticsSyncMode::merge,
                    reset_minutes, zone, statistics::current_time_milliseconds(), &reason)) {
                run->callback(std::nullopt, unavailable(std::move(reason)));
                return;
            }
        }
        if (failures[2]) {
            run->callback(std::nullopt, failures[2]);
            return;
        }
        if (run->remote.audio) {
            import_audio(storage, folder, *run->remote.audio);
        }
        run->callback(run->root, std::nullopt);
    }

    void import_book(const Import& run, bool stats, bool audio, DriveTransport::Progress progress) {
        drive.download_file(run->files.book_data->id, std::move(progress),
                            [this, guard = owner, run](auto bytes, auto error) {
                                if (guard) {
                                    finish_import(run, 0,
                                                  bytes
                                                      ? extract(run, *bytes)
                                                      : Error{error.value_or(GoogleDriveError{})});
                                }
                            });
        detail::read_remote(drive, run->files, stats, audio,
                            [this, guard = owner, run](RemoteSidecars data) {
                                if (guard) {
                                    run->remote = std::move(data);
                                    finish_import(run, 1, {});
                                }
                            });
    }
};

TtuSync::TtuSync(TtuDrive& drive, books::BookStorage& storage, BookDataConverter converter,
                 int reset_minutes, QTimeZone zone, QObject* parent)
    : QObject(parent),
      state_(std::make_unique<State>(
          State{this, drive, storage, std::move(converter), reset_minutes, std::move(zone)})) {}

TtuSync::~TtuSync() = default;

void TtuSync::sync_book(books::BookMetadata book, std::optional<SyncDirection> direction,
                        TtuSyncOptions options, ResultCallback<TtuResult> callback) {
    state_->start(std::make_shared<SyncRun>(SyncRun{std::move(book),
                                                    direction,
                                                    options,
                                                    std::move(callback),
                                                    true,
                                                    {},
                                                    {},
                                                    {},
                                                    {},
                                                    DriveSyncFiles({}),
                                                    {},
                                                    {}}));
}

void TtuSync::import_google_drive_book(DriveSyncFiles files, bool sync_stats, bool sync_audio_book,
                                       DriveTransport::Progress progress,
                                       ResultCallback<std::filesystem::path> callback) {
    if (!files.book_data) {
        callback(std::nullopt, GoogleDriveError{});
    } else if (!state_->converter.import_zip) {
        callback(std::nullopt, unavailable("Book data conversion is not configured"));
    } else {
        auto run = std::make_shared<ImportRun>(
            ImportRun{std::move(files), std::move(callback), {}, {}, {}});
        state_->import_book(run, sync_stats, sync_audio_book, std::move(progress));
    }
}

}  // namespace niratan::sync
