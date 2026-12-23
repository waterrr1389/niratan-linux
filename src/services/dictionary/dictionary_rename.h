// SPDX-License-Identifier: GPL-3.0-or-later
//
// Carries the new title of an updated dictionary into every profile, as the
// profiles share the dictionary files.
//
// What a profile stores under the title belongs to one type: its entry in
// dictionary_config.json to the updated type, collapsed.json and the
// {single-glossary-NAME} mappings in anki_config.json to term dictionaries, and
// the sort dictionary in dictionary_settings.json to frequency dictionaries.
// An entry keeps its place, enabled state and category; a leftover entry of the
// new title gives way to it. The global anki_config.json, which repeats the
// default profile's mappings, is renamed too.
//
// A file that does not name the dictionary is not written. A damaged or
// unreadable one is left as it is while the others are still renamed.

#pragma once

#include <filesystem>
#include <string>

#include "models/dictionary/dictionary_config.h"

namespace niratan::profiles {
class ProfileRepository;
}

namespace niratan::dictionary {

struct DictionaryRename {
    DictionaryType type;
    // The directory it was installed in, which the config lists.
    std::string old_directory;
    std::string old_title;
    // The importer names the new directory after the title.
    std::string new_title;
};

// False when a file could not be read or written. The repository must be
// rooted at data_root.
bool rename_in_profiles(const std::filesystem::path& data_root,
                        const profiles::ProfileRepository& repository,
                        const DictionaryRename& rename);

}  // namespace niratan::dictionary
