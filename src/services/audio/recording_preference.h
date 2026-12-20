// SPDX-License-Identifier: GPL-3.0-or-later
//
// The active profile's preferred word recording, kept in its word_audio.json:
//   {"preferredRecording": {"source": "<URL template>", "kind": "OALD10 US"}}
// An empty kind is the source's first recording, kept for a recording without
// a name. A missing file, a missing key, or a value without a non-empty source
// and a kind string means no preference. Other keys in the file are kept on
// every write; a file that is not a JSON object is never overwritten.
//
// The active profile is resolved from the profile index on every call, so a
// store kept across a profile switch reads and writes the newly active one.

#pragma once

#include <filesystem>
#include <optional>

#include "models/dictionary/audio_source.h"

namespace niratan::audio {

class RecordingPreferenceStore {
   public:
    explicit RecordingPreferenceStore(std::filesystem::path data_root);
    // The store under storage::data_root(); none when there is no data root.
    static std::optional<RecordingPreferenceStore> at_data_root();

    std::optional<dictionary::PreferredRecording> load() const;
    // Refuses an empty source; the kind is trimmed. False when the file could
    // not be written, including a damaged file that is left untouched.
    bool save(const dictionary::PreferredRecording& recording) const;
    // Drops the preference; true when none is stored afterwards.
    bool forget() const;

   private:
    std::optional<std::filesystem::path> file() const;

    std::filesystem::path data_root_;
};

}  // namespace niratan::audio
