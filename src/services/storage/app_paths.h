// SPDX-License-Identifier: GPL-3.0-or-later
//
// Where Niratan keeps its data on Linux; the internal layout matches
// Niratan-win's AppDataHelper.
//
// resolve_within() confines a stored relative path to a root: absolute paths
// and ".." components are rejected, "." components are removed by the normal
// form. Names are not otherwise validated or normalized.

#pragma once

#include <filesystem>
#include <optional>
#include <string_view>

#include "services/storage/app_roots.h"

namespace niratan::dictionary {
enum class DictionaryType;
}

namespace niratan::storage {

// The imported dictionary directories, <data_root>/dictionaries; empty when
// the data root is empty.
std::filesystem::path dictionaries_root();

// The typed dictionary directory, <dictionaries_root>/<Type> (Term,
// Frequency, Pitch or Kanji); empty when the data root is empty.
std::filesystem::path dictionary_type_directory(dictionary::DictionaryType type);

// nullopt when the path is absolute or contains "..".
std::optional<std::filesystem::path> resolve_within(const std::filesystem::path& root,
                                                    std::string_view relative);

}  // namespace niratan::storage
