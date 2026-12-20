// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "models/dictionary/lookup_result.h"
#include "services/dictionary/lookup_configuration.h"

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace niratan::dictionary {

// Owns one DictionaryQuery and one Lookup for a language. The hoshidicts
// objects stay behind this type.
//
// The configuration constructor registers every list with its own
// dictionary type and ranks the returned results by the configuration's
// frequency order and dictionary after the library's truncation. The
// language-only constructor is the term-only, automatic-order form used by
// media and by callers that do not build a profile query.
class DictionaryQueryService {
   public:
    explicit DictionaryQueryService(const LookupConfiguration& configuration);
    DictionaryQueryService(std::string_view language_id,
                           const std::vector<std::filesystem::path>& term_dictionaries);
    ~DictionaryQueryService();

    DictionaryQueryService(const DictionaryQueryService&) = delete;
    DictionaryQueryService& operator=(const DictionaryQueryService&) = delete;

    // scan_length is measured in Unicode scalar values.
    LookupOutcome lookup(std::string_view text, int max_results, int scan_length) const;

    // The media file a term dictionary stores under path, or an empty string
    // when the dictionary or path is unknown. Bytes are returned unchanged.
    // A zero length or null view from hoshidicts is empty.
    std::string media_file(std::string_view dictionary, std::string_view path) const;

    // Dictionary styles keyed by dictionary name.
    std::vector<std::pair<std::string, std::string>> dictionary_styles() const;

   private:
    struct State;
    std::unique_ptr<State> state_;
};

}  // namespace niratan::dictionary
