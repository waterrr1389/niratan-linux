// SPDX-License-Identifier: GPL-3.0-or-later
// The per-book ttu progress baseline that resolve_progress (ttu_progress.h)
// reads. Linux only: Swift keeps no such state for ttu, and nothing here
// reaches Drive or another client.
//
// The baseline lives in the book folder as ttu_sync_baseline.json:
//   {"localModified": <Unix ms>, "remoteModified": <Unix ms>}
// Both members are integers; a file missing either one, holding a non-integer
// value, or that cannot be parsed reads as no baseline, so the next sync falls
// back to newer-wins and writes a fresh one. Deleting the book folder removes
// it with the book. save replaces the file atomically and reports failure.

#pragma once

#include "services/books/book_storage.h"
#include "ttu_progress.h"

#include <string_view>

namespace niratan::sync {

inline constexpr auto ttu_baseline_file = "ttu_sync_baseline.json";

std::optional<TtuBaseline> load_ttu_baseline(const books::BookStorage& storage,
                                             std::string_view folder);
bool save_ttu_baseline(const books::BookStorage& storage, std::string_view folder,
                       const TtuBaseline& baseline);

}  // namespace niratan::sync
