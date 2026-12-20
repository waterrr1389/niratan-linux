// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>

namespace niratan::anki {

enum class DictionaryCategory { none, monolingual, bilingual, exclude };

// A term dictionary in the order the user ranked it.
struct TermDictionary {
    std::string title;
    DictionaryCategory category = DictionaryCategory::none;
};

}  // namespace niratan::anki
