// SPDX-License-Identifier: GPL-3.0-or-later
//
// Private JSON codec of AnkiConfigStore. An absent or null optional member is
// empty, a required member or a wrong type fails the whole document, and stored
// enum values must match exactly. Encoding omits empty optional members and
// writes no members beyond these.
//
// Integer members decode as 32-bit, so a value beyond that range makes the
// document undecodable. Hoshi Reader's format allows 64-bit integers, but real
// configuration values stay far inside 32 bits.

#pragma once

#include <QJsonDocument>
#include <QJsonObject>

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "models/anki/note_type.h"
#include "services/anki/anki_config.h"
#include "services/anki/duplicate_scope.h"

namespace niratan::anki::detail {

// Compression members shared by both files.
struct CompressionFields {
    std::optional<bool> compress_video_screenshots;
    std::optional<bool> compress_images;
    std::optional<double> image_compression_quality;
    std::optional<ImageCompressionFormat> image_compression_format;
    std::optional<int> animated_avif_maximum_height;
    std::optional<int> animated_avif_frames_per_second;
    std::optional<AudioCompressionFormat> audio_compression_format;
    std::optional<int> audio_compression_bitrate_kbps;
};

struct CommonFields {
    std::optional<std::string> selected_deck;
    std::optional<std::string> selected_note_type;
    bool allow_dupes = false;
    std::optional<bool> compact_glossaries;
    std::optional<bool> embed_media;
    std::map<std::string, std::string, std::less<>> field_mappings;
    std::optional<std::string> tags;
    std::optional<std::string> popup_selection_text_fallback;
    CompressionFields compression;
};

// The per-profile file.
struct ProfileDocument : CommonFields {
    DuplicateScope duplicate_scope = DuplicateScope::collection;
    bool check_all_models = false;
};

// The transport object in the global file.
struct TransportDocument {
    std::optional<std::string> url;
    int timeout = 10;
    DuplicateScope duplicate_scope = DuplicateScope::collection;
    bool check_all_models = false;
    bool force_sync = false;
    std::optional<std::string> api_key;
};

// The global file.
struct GlobalDocument : CommonFields {
    std::vector<std::string> available_decks;
    std::vector<NoteType> available_note_types;
    std::optional<bool> use_anki_connect;
    std::optional<TransportDocument> anki_connect_config;
};

std::optional<ProfileDocument> decode_profile(const QJsonDocument& document);
std::optional<GlobalDocument> decode_global(const QJsonDocument& document);

QJsonObject encode_profile(const ProfileDocument& profile);
QJsonObject encode_global(const GlobalDocument& global);

// Defaults for absent values and clamping of out-of-range ones.
CompressionFields effective_compression(const CompressionFields& compression);

// apply_profile copies a decoded profile into settings; reset_profile restores
// the defaults for a missing or undecodable one.
void apply_profile(const ProfileDocument& profile, AnkiSettings& settings);
void reset_profile(AnkiSettings& settings);

}  // namespace niratan::anki::detail
