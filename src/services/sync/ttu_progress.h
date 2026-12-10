// SPDX-License-Identifier: GPL-3.0-or-later
// SyncManager.swift: parseProgressTimestamp, parseAudioBookTimestamp,
// determineSyncDirection, shouldImportAudioBook and mergeStatistics.
// Timestamps come from the millisecond filename field, not Drive metadata.
// An absent local or remote progress date loses to a present one; equal dates
// are synced. Statistics replace returns the incoming rows as given; merge
// uses dateKey and keeps the local row on equal or older incoming timestamps.
//
// Progress conflicts
// ------------------
// Owner decision; Swift's ttu sync has no prompt and lets the newer timestamp
// win (determineSyncDirection), which loses a position when both devices read
// since they last agreed. resolve_progress decides a sync that names no
// direction from three timestamps, all Unix milliseconds:
//   local    the local bookmark's lastModified,
//   remote   the timestamp field of the Drive progress file's name,
//   baseline the pair both sides held after this device's last successful
//            import, export or synced result for the book (TtuBaseline).
// Rules, in order:
//   1. No local date: pull when the remote has one, else synced. No remote
//      date: push. (A missing side always loses, as determine_direction.)
//   2. No baseline (a book's first sync after this rule existed, or on this
//      device): determine_direction decides silently, newer wins.
//   3. The local side moved when its date differs from baseline.local_ms by
//      more than 1 ms: a bookmark stamped with Drive's milliseconds goes
//      through reference seconds as a double, and reading it back may land
//      1 ms below. The remote side moved when its date differs from
//      baseline.remote_ms at all, since the file name carries the integer.
//   4. Neither moved: synced. Only local moved: push. Only remote moved:
//      pull.
//   5. Both moved: when remote_characters is known and is within one
//      character of the local characterCount, the two sides hold the same
//      position and the result is synced; otherwise conflict. Both sides
//      store this same integer (Bookmark.characterCount and ttu's
//      exploredCharCount; an import copies it unchanged), so the comparison
//      needs no percentage. The one-character allowance covers the reader
//      re-deriving characterCount from a floating chapter progress when it
//      saves an imported position (ReaderViewModel::persist_bookmark), the
//      same rounding Swift's SyncBookmarkProjection.isUnchanged allows.
//      Without remote_characters a both-moved case is a conflict; the caller
//      reads the progress file and asks again before reporting it.
// A conflict is never resolved here: the caller writes nothing on either side
// and the user picks one (keep this device: a forced export; use the other
// device: a forced import). Forced directions bypass resolve_progress.
//
// push_timestamp is the date an export writes: the local date, or one
// millisecond past the remote date when the remote is not older, so clients
// that let the newer timestamp win take the exported position instead of
// pushing their own back.

#pragma once

#include "drive_files.h"
#include "models/books/book_position.h"
#include "models/statistics/statistics.h"

namespace niratan::sync {

// Both sides of a progress conflict as the prompt shows them. Progress is a
// fraction of the book: the local one is characterCount over the book's
// character count, the remote one the progress file's own `progress`.
struct TtuConflict {
    double local_progress = 0;
    std::int64_t local_ms = 0;
    double remote_progress = 0;
    std::int64_t remote_ms = 0;
    bool operator==(const TtuConflict&) const = default;
};

struct TtuResult {
    enum class Kind { synced, imported, exported, skipped, conflict };

    TtuResult() = default;
    TtuResult(Kind kind, std::string title, int character_count,
              std::optional<TtuConflict> conflict = std::nullopt)
        : kind(kind), title(std::move(title)), character_count(character_count),
          conflict(conflict) {}

    Kind kind = Kind::skipped;
    std::string title;
    int character_count = 0;
    // Set only for Kind::conflict.
    std::optional<TtuConflict> conflict;
    bool operator==(const TtuResult&) const = default;
};

struct TtuBaseline {
    std::int64_t local_ms = 0;
    std::int64_t remote_ms = 0;
    bool operator==(const TtuBaseline&) const = default;
};

enum class ProgressAction { synced, push, pull, conflict };

std::optional<std::int64_t> parse_progress_timestamp(std::string_view file_name);
std::optional<std::int64_t> parse_audio_book_timestamp(std::string_view file_name);
SyncDirection determine_direction(const std::optional<books::Bookmark>& local,
                                  const std::optional<DriveFile>& progress_file);
// The bookmark's lastModified as Unix milliseconds, truncated as the export
// stamps it; empty without a date.
std::optional<std::int64_t> bookmark_milliseconds(const books::Bookmark& bookmark);
ProgressAction resolve_progress(const std::optional<books::Bookmark>& local,
                                const std::optional<DriveFile>& progress_file,
                                const std::optional<TtuBaseline>& baseline,
                                std::optional<int> remote_characters);
std::int64_t push_timestamp(std::int64_t local_ms, std::optional<std::int64_t> remote_ms);
bool should_import_audio_book(const std::optional<DriveFile>& remote_file,
                              std::optional<std::int64_t> local_mtime_ms);
std::vector<statistics::Statistics>
merge_statistics(const std::vector<statistics::Statistics>& local,
                 const std::vector<statistics::Statistics>& external,
                 statistics::StatisticsSyncMode mode);

}  // namespace niratan::sync
