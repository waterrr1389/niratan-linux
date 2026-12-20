// SPDX-License-Identifier: GPL-3.0-or-later
//
// What card field rendering and mining read from the mining session.
//
// The caller supplies the served URLs of the book cover and audio for
// rendering and a separate local cover path for attachments. An empty string
// means absent. The popup's mined cue audio travels as bytes with its format
// extension.

#pragma once

#include <QByteArray>

#include <optional>
#include <string>

#include "models/dictionary/term_dictionary.h"

namespace niratan::anki {

struct VideoMiningContext {
    std::string file_name;
    std::string cue_text;
    double cue_start = 0;
    double cue_end = 0;
    std::optional<std::string> previous_cue_text;
    std::optional<std::string> next_cue_text;
    std::optional<std::string> screenshot_filename;
    std::optional<std::string> audio_clip_filename;
    // Local paths of the files when no file name was set.
    std::optional<std::string> screenshot_path;
    std::optional<std::string> audio_clip_path;
    // Why the capture failed, shown by the mining gate instead of its own
    // message. Empty when the capture did not report a reason.
    std::optional<std::string> screenshot_error_message;
    std::optional<std::string> audio_clip_error_message;
};

struct MiningContext {
    std::string sentence;
    std::optional<std::string> document_title;
    std::string cover_url;
    std::string sasayaki_audio_url;
    std::optional<VideoMiningContext> video;
    // Empty means no cover attachment source, even when cover_url is set.
    std::string cover_path;
    // The popup's mined cue audio, when the mine waited for it. An empty
    // optional keeps a {sasayaki-audio} mapping out of the note.
    std::optional<QByteArray> sasayaki_audio_data;
    // File extension of sasayaki_audio_data, from the same settings snapshot as
    // the export.
    std::string sasayaki_audio_format = "m4a";
};

}  // namespace niratan::anki
