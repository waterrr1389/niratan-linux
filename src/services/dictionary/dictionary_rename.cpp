// SPDX-License-Identifier: GPL-3.0-or-later

#include "dictionary_rename.h"

#include <QJsonArray>

#include <algorithm>
#include <vector>

#include "services/anki/anki_config.h"
#include "services/dictionary/dictionary_config_store.h"
#include "services/profiles/profile_repository.h"
#include "services/settings/settings_store.h"
#include "services/storage/json_file.h"

namespace niratan::dictionary {
namespace {

using storage::JsonReadStatus;

std::vector<DictionaryEntry>* entries_of(DictionaryConfig& config, DictionaryType type) {
    switch (type) {
        case DictionaryType::term:
            return &config.term_dictionaries;
        case DictionaryType::frequency:
            return &config.frequency_dictionaries;
        case DictionaryType::pitch:
            return &config.pitch_dictionaries;
        case DictionaryType::kanji:
            return config.kanji_dictionaries ? &*config.kanji_dictionaries : nullptr;
    }
    return nullptr;
}

bool rename_entry(const std::filesystem::path& path, const DictionaryRename& rename) {
    if (storage::read_json_file(path).status == JsonReadStatus::missing) {
        return true;
    }
    auto config = load_dictionary_config(path);
    if (!config) {
        return false;
    }
    auto* entries = entries_of(*config, rename.type);
    if (entries == nullptr ||
        !std::ranges::contains(*entries, rename.old_directory, &DictionaryEntry::file_name)) {
        return true;
    }
    std::erase_if(*entries, [&](const auto& entry) { return entry.file_name == rename.new_title; });
    for (auto& entry : *entries) {
        if (entry.file_name == rename.old_directory) {
            entry.file_name = rename.new_title;
        }
    }
    return save_dictionary_config(path, *config);
}

bool rename_collapsed(const std::filesystem::path& path, const DictionaryRename& rename) {
    const auto read = storage::read_json_file(path);
    if (read.status == JsonReadStatus::missing) {
        return true;
    }
    auto titles = load_collapsed_dictionaries(path);
    // Contents that are not a list of titles load as no titles.
    if (!read.document.isArray() || (titles.empty() && !read.document.array().isEmpty())) {
        return false;
    }
    if (titles.erase(rename.old_title) == 0) {
        return true;
    }
    titles.insert(rename.new_title);
    return save_collapsed_dictionaries(path, titles);
}

bool rename_frequency_sort(settings::SettingsStore& store, const std::string& profile_id,
                           const DictionaryRename& rename) {
    auto load = store.dictionary(profile_id);
    if (load.status == settings::LoadStatus::invalid) {
        return false;
    }
    if (load.settings.frequency_sort_dictionary != rename.old_title) {
        return true;
    }
    load.settings.frequency_sort_dictionary = rename.new_title;
    return store.save_dictionary(profile_id, load.settings) == settings::StoreError::none;
}

}  // namespace

bool rename_in_profiles(const std::filesystem::path& data_root,
                        const profiles::ProfileRepository& repository,
                        const DictionaryRename& rename) {
    settings::SettingsStore store(data_root);
    bool ok = true;
    for (const auto& profile : repository.index().profiles) {
        const auto directory = repository.profile_directory(profile.id);
        if (!directory) {
            continue;
        }
        ok &= rename_entry(*directory / "dictionary_config.json", rename);
        if (rename.type == DictionaryType::term) {
            ok &= rename_collapsed(*directory / "collapsed.json", rename);
        } else if (rename.type == DictionaryType::frequency) {
            ok &= rename_frequency_sort(store, profile.id, rename);
        }
    }
    if (rename.type == DictionaryType::term) {
        ok &= anki::AnkiConfigStore(data_root, repository)
                  .rename_dictionary(rename.old_title, rename.new_title);
    }
    return ok;
}

}  // namespace niratan::dictionary
