// SPDX-License-Identifier: GPL-3.0-or-later
//
// The active profile's content language and dictionary settings, kept current
// while another window edits them through the files.
//
// The index is read without constructing ProfileRepository, whose construction
// can rewrite the index and so notify the watch. A missing file, an unsafe
// profile ID or an invalid file seen first gives the default settings; an
// invalid live edit keeps the last good settings of the same profile.
//
// dictionary_config.json and collapsed.json feed the popup's collapse and
// exclude sets. They are compared byte for byte, a missing file counting as
// empty, so an identical rewrite reports nothing.
//
// Directories are watched as well as files, which survives atomic replacement
// and notices a file that does not exist yet. An empty data root reads and
// watches nothing.

#pragma once

#include <QFileSystemWatcher>
#include <QObject>

#include <filesystem>
#include <string>
#include <string_view>

#include "models/profiles/dictionary_settings.h"

namespace niratan::settings {

class DictionarySettingsWatch : public QObject {
    Q_OBJECT

   public:
    // Under storage::data_root().
    explicit DictionarySettingsWatch(QObject* parent = nullptr);
    explicit DictionarySettingsWatch(std::filesystem::path data_root, QObject* parent = nullptr);

    // Rereads the index, the settings and the two dictionary files. Returns
    // whether the language, the settings, the settings file or the bytes of
    // either dictionary file changed.
    bool reload();

    std::string_view language_id() const { return language_id_; }
    const profiles::DictionaryProfileSettings& settings() const { return settings_; }

   signals:
    // A watched path changed and reload() reported a change.
    void changed();

   private:
    void on_path_changed();

    std::filesystem::path data_root_;
    QFileSystemWatcher watcher_;
    std::filesystem::path settings_file_;
    std::filesystem::path config_file_;
    std::filesystem::path collapsed_file_;
    std::string config_bytes_;
    std::string collapsed_bytes_;
    profiles::DictionaryProfileSettings settings_ = profiles::default_dictionary_settings();
    std::string_view language_id_ = "ja";
};

}  // namespace niratan::settings
