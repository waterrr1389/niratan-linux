// SPDX-License-Identifier: GPL-3.0-or-later
//
// The recommended dictionaries per content language. Every entry has either an
// index URL (a remote Yomitan index that names a download) or a direct
// download URL. An index URL is fetched and decoded as DictionaryIndex to find
// its downloadUrl; a direct download URL is fetched as the archive.

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "models/dictionary/dictionary_config.h"
#include "models/profiles/content_language.h"

namespace niratan::dictionary {

struct DictionaryRecommendation {
    std::string id;
    std::string name;
    DictionaryType type = DictionaryType::term;
    std::optional<std::string> index_url;
    std::optional<std::string> download_url;
    profiles::ContentLanguage language = profiles::ContentLanguage::japanese;

    bool operator==(const DictionaryRecommendation&) const = default;
};

const std::vector<DictionaryRecommendation>& dictionary_recommendations();

// Filtering preserves the full table's order.
std::vector<DictionaryRecommendation>
dictionary_recommendations_for(profiles::ContentLanguage language);

}  // namespace niratan::dictionary
