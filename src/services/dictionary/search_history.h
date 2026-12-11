// SPDX-License-Identifier: GPL-3.0-or-later
//
// The dictionary page's search history. Follows Hoshi Reader d7bdfdc
// Features/Dictionary/DictionarySearchView.swift (SearchHistoryEntry,
// maxSearchHistory, addToSearchHistory, saveSearchHistory,
// loadSearchHistory, onClear), 185bcf5 (onDelete) and Core/BookStorage.swift
// (FileNames.searchHistory, save, load).
//
// One history for the application, not per profile, at
// <data root>/search_history.json: a JSON array of {"term": string, "date":
// number}, newest first. `date` is seconds since 2001-01-01T00:00:00Z as
// Swift's JSONEncoder writes a Date, with its sub-second part. A missing,
// unreadable or undecodable file (not an array, or any entry with a missing or
// wrongly typed member) loads as an empty history and is not rewritten by
// loading; unknown members are ignored. Every change writes the whole array,
// indented, through an atomic replace. Member order inside an entry is not
// specified, as in Swift's encoder.
//
// add removes every entry whose term equals the given one, inserts it first
// with the given date and keeps the first max_search_history entries. remove
// drops every entry with that term; clear empties the history. Each saves.
// Terms are compared byte for byte; Swift's String equality also treats
// canonically equivalent spellings as equal, which ordinary input does not
// produce. Callers trim and filter the term (DictionarySearchView.runLookup).

#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace niratan::dictionary {

inline constexpr std::size_t max_search_history = 1000;

struct SearchHistoryEntry {
    std::string term;
    // Seconds since 2001-01-01T00:00:00Z.
    double date = 0;

    bool operator==(const SearchHistoryEntry&) const = default;
};

std::filesystem::path search_history_path(const std::filesystem::path& data_root);

class SearchHistory {
   public:
    // Loads the file once; nothing is written.
    explicit SearchHistory(std::filesystem::path data_root);

    const std::vector<SearchHistoryEntry>& entries() const;

    void add(std::string term, double date);
    void remove(std::string_view term);
    void clear();

   private:
    void save() const;

    std::filesystem::path data_root_;
    std::vector<SearchHistoryEntry> entries_;
};

}  // namespace niratan::dictionary
