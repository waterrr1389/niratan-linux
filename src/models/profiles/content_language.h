// SPDX-License-Identifier: GPL-3.0-or-later
//
// The profile content language and its character counting.
//
// Only Japanese ("ja") and English ("en") exist. normalize_language trims
// Unicode whitespace and newlines, lowercases (Qt's Unicode mapping), then
// keeps the text before the first "-" or "_" as the primary tag; leading
// separators are skipped, and an empty or unknown tag has no language.
//
// display_count is the Japanese raw count, or ceil(count / 5) for English;
// negative input clamps to zero. raw_characters is the inverse: the Japanese
// count, or five times the English display count, also clamped at zero.

#pragma once

#include <optional>
#include <string_view>

namespace niratan::profiles {

enum class ContentLanguage { japanese, english };

// "ja" or "en", the stored values.
std::string_view language_id(ContentLanguage language);

// nullopt when the tag is missing, empty or not ja/en.
std::optional<ContentLanguage> normalize_language(std::string_view language);

int display_count(ContentLanguage language, int raw_characters);

int raw_characters(ContentLanguage language, int display_count);

}  // namespace niratan::profiles
