// SPDX-License-Identifier: GPL-3.0-or-later
//
// How many Anki cards the application made on each day. Anki is not asked: a
// card counts on the day it was made here, when Anki took it or it entered the
// offline queue, and stays counted whatever happens to it later.
//
// <data root>/anki_cards_by_day.json is an object from the local date
// (yyyy-MM-dd) to that day's count. A missing or damaged file, day or number
// counts as zero.

#pragma once

#include <QDate>

#include <filesystem>

namespace niratan::anki {

int cards_made(const std::filesystem::path& data_root, const QDate& day);

// Adds one card to the day. False when the file could not be written.
bool count_card_made(const std::filesystem::path& data_root, const QDate& day);

}  // namespace niratan::anki
