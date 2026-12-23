// SPDX-License-Identifier: GPL-3.0-or-later
//
// The per-profile settings store: reader_settings.json and
// dictionary_settings.json in each profile's directory. The global
// settings.json belongs to services/settings/global_settings.h.
//
// The active profile is resolved from the profile index on every call, so a
// store kept across a profile switch reads and writes the newly active
// profile. Resolving it never writes profiles.json. The store holds no settings
// in memory; the caller owns the values and calls save or load.
//
// Profile IDs are opaque strings from ProfileRepository; the store only checks
// that an ID is a safe directory name.
//
// shared() gives every production consumer the same store for the current data
// root while any of them holds it. Another HOME or XDG_DATA_HOME gets its own
// store, released with its last holder, so no state carries between roots.
//
// update_active_reader reads the active profile's current file, applies one
// edit and writes the result, so an edit from one consumer never restores
// another consumer's stale copy of an unrelated field. A missing file starts
// from the defaults; an undecodable file is left untouched and returns
// io_error.
//
// refresh() runs the subscribed callbacks. A consumer calls it when the active
// profile may have changed (the Settings page appearing).
//
// View models use create() or shared() so file access stays in the service
// layer. The explicit-path constructor is for tests.

#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "models/profiles/dictionary_settings.h"
#include "models/profiles/reader_settings.h"
#include "services/settings/settings_status.h"

namespace niratan::settings {

// The active profile's reader settings, with the status of the file.
// On missing, settings are the defaults. On invalid, settings are the
// defaults and error holds the reason; the file is left untouched.
struct ReaderLoad {
    LoadStatus status = LoadStatus::missing;
    profiles::ReaderProfileSettings settings = profiles::default_reader_settings();
    std::string error;
};

struct DictionaryLoad {
    LoadStatus status = LoadStatus::missing;
    profiles::DictionaryProfileSettings settings = profiles::default_dictionary_settings();
    std::string error;
};

class SettingsStore {
   public:
    // Production entry point. Calls storage::data_root() and resolves the
    // active profile from ProfileRepository. Returns nullopt when the data
    // root is unusable.
    static std::optional<SettingsStore> create();

    // The process-wide store for storage::data_root(); null when the data
    // root is unusable.
    static std::shared_ptr<SettingsStore> shared();

    // Test entry point. The data root must be a writable directory.
    explicit SettingsStore(std::filesystem::path data_root);

    std::string active_profile_id() const;

    ReaderLoad active_reader() const;
    DictionaryLoad active_dictionary() const;
    DictionaryLoad dictionary(std::string_view profile_id) const;

    StoreError save_active_reader(const profiles::ReaderProfileSettings& settings);
    StoreError save_active_dictionary(const profiles::DictionaryProfileSettings& settings);

    StoreError
    update_active_reader(const std::function<void(profiles::ReaderProfileSettings&)>& edit);

    std::size_t subscribe(std::function<void()> listener);
    void unsubscribe(std::size_t token);
    void refresh();

    // Arbitrary profile access. load_* returns nullopt when the profile has
    // no settings file or the file is damaged.
    std::optional<profiles::ReaderProfileSettings> load_reader(std::string_view profile_id) const;
    std::optional<profiles::DictionaryProfileSettings>
    load_dictionary(std::string_view profile_id) const;

    StoreError save_reader(std::string_view profile_id,
                           const profiles::ReaderProfileSettings& settings);
    StoreError save_dictionary(std::string_view profile_id,
                               const profiles::DictionaryProfileSettings& settings);

    // The stored dictionary settings of a profile that is not the applied one.
    // An unsafe or missing profile returns the fallback.
    profiles::DictionaryProfileSettings
    dictionary_settings_for(std::string_view profile_id,
                            const profiles::DictionaryProfileSettings& fallback) const;

   private:
    std::optional<std::filesystem::path> profile_directory(std::string_view profile_id) const;

    std::filesystem::path data_root_;
    std::filesystem::path profiles_directory_;
    std::string active_profile_id_;
    std::map<std::size_t, std::function<void()>> listeners_;
    std::size_t next_token_ = 0;
};

}  // namespace niratan::settings
