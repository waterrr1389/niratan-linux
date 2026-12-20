// SPDX-License-Identifier: GPL-3.0-or-later
// SyncManager.swift: syncBook, syncBookOnce, importGoogleDriveBook and the
// bookmark, statistics and audiobook import/export helpers.
//
// What the ttu_* files under services/sync write to Google Drive, and the
// local book files they mirror (progress, bookmarks, statistics, audiobook
// positions, file and folder names), is the ttu format that Hoshi Reader and
// Niratan read and write on other devices. It stays exactly as they write
// it.
// A Drive 404 clears both folder caches and retries the whole book once.
// Import-only can import newer audio before an otherwise synced result, based
// on the local playback sidecar's modification time. Progress export stamps
// the saved bookmark with the same truncated Unix milliseconds sent to Drive.
// Zip conversion is injected; without a converter no zip transfer is started.
// An import without a converter or extracted book reports unavailable.
//
// Without a requested direction the progress decision is resolve_progress
// (ttu_progress.h) over the book's baseline (ttu_baseline.h), not
// determine_direction alone. When both sides moved, the progress file is read
// before deciding, so a conflict result carries both positions. A conflict
// writes nothing: no Drive file, no bookmark, no statistics or audiobook, no
// baseline. import_only skips a push; push_only, the reader close,
// skips a pull, so the reader never moves a closing book and the next open
// imports instead. A requested direction is the user's own choice (the manual
// Import and Export entries and both answers to a conflict) and bypasses the
// decision. Every export stamps the progress file and the saved bookmark with
// push_timestamp. The baseline is written after each import or export that
// wrote progress and after a synced result where both sides have a date,
// including the import of a new Drive book; a skipped, conflicting or failed
// sync leaves it unchanged.
//
// A push_only sync whose decision is synced (neither side's progress moved,
// as when the reader only listened) still sends what Swift's forced export
// would: the merged statistics, and the audiobook position
// when the local playback file is newer than Drive's audioBook file or Drive
// has none. The progress file and the bookmark are not written; the baseline
// is rewritten with the dates both sides already hold, as for any synced
// result. The result stays synced.
//
// A pull, chosen or requested, reads the local bookmark again just before
// writing; when it differs from the one the sync started with (the open
// reader saved a page meanwhile), nothing is imported and the result is
// skipped, so the reader's newer position stays and its own upload carries
// it. Swift overwrites it (SyncManager.syncBookOnce loads the bookmark once
// and importProgress saves over it).
//
// An export likewise saves the stamped bookmark only while the stored one is
// still the bookmark it uploaded. A page saved during the upload stays; the
// baseline then pairs the uploaded bookmark's own date with Drive's new date,
// so the next sync sees only the local side moved and pushes that page.
// Swift's exportProgress saves over it.
//
// A pull the decision chose (no requested direction) keeps what a skipped
// close left on this device: statistics import with Merge
// whatever the stored mode, so local-only days survive and reach Drive with
// the next upload, and the audiobook position is imported only when Drive's
// audioBook file is newer than the local playback file (should_import_audio_book,
// the rule the import-only synced path already uses). A requested import, the
// manual Import entry and "use the other device", keeps Swift's behaviour:
// the stored statistics mode and Drive's audiobook position.

#pragma once

#include "services/books/book_storage.h"
#include "ttu_convert.h"
#include "ttu_drive.h"
#include "ttu_progress.h"

#include <QTimeZone>

namespace niratan::sync {

struct BookDataConverter {
    using Convert =
        std::function<TtuExportOutcome(const std::filesystem::path&, const std::filesystem::path&)>;
    Convert export_zip;
    Convert import_zip;
};

struct TtuSyncOptions {
    bool sync_book_data = false;
    bool sync_stats = false;
    statistics::StatisticsSyncMode stats_mode = statistics::StatisticsSyncMode::merge;
    bool sync_audio_book = false;
    bool import_only = false;
    bool push_only = false;
};

class TtuSync : public QObject {
    Q_OBJECT

   public:
    TtuSync(TtuDrive& drive, books::BookStorage& storage, BookDataConverter converter,
            int reset_minutes, QTimeZone zone, QObject* parent = nullptr);
    ~TtuSync() override;
    void sync_book(books::BookMetadata book, std::optional<SyncDirection> direction,
                   TtuSyncOptions options, TtuDrive::ResultCallback<TtuResult> callback);
    void import_google_drive_book(DriveSyncFiles files, bool sync_stats, bool sync_audio_book,
                                  DriveTransport::Progress progress,
                                  TtuDrive::ResultCallback<std::filesystem::path> callback);

   private:
    struct State;
    std::unique_ptr<State> state_;
};

}  // namespace niratan::sync
