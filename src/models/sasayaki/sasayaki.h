// SPDX-License-Identifier: GPL-3.0-or-later
//
// Audiobook data and the files stored next to a book: sasayaki_match.json holds
// SasayakiMatchData and sasayaki_playback.json holds SasayakiPlaybackData.
//
// In the match codecs id, startTime, endTime, text, chapterIndex, start and
// length are required, and matches and unmatched are required on the document.
// contextInferred is optional, absent or null reads as false, and the encoder
// writes it only when it is true, which is the only value the matcher
// produces. Integer properties decode only from numbers without a fractional
// part that fit int. A null in a required key, a missing key or a value of
// another type rejects the whole document; extra keys are ignored.
//
// For playback lastPosition is required, delay defaults to 0 and rate to 1 when
// absent or null. audioBookmark is a Base64 string (standard alphabet with
// padding), the format shared with the Apple application. Qt's decoder ignores
// characters outside the alphabet instead of rejecting malformed Base64. rate
// is stored as a JSON number and narrowed to float.
//
// A document whose root is not an object is rejected. Encoding omits an absent
// optional key rather than writing null.
//
// reader_progress is the cue's character offset over the chapter's character
// count, clamped to 0...1, and 0 for a chapter with no characters.

#pragma once

#include <QByteArray>
#include <QJsonDocument>

#include <optional>
#include <string>
#include <vector>

namespace niratan::sasayaki {

struct SasayakiCue {
    std::string id;
    double start_time = 0.0;
    double end_time = 0.0;
    std::string text;

    bool operator==(const SasayakiCue&) const = default;
};

struct SasayakiMatch {
    std::string id;
    double start_time = 0.0;
    double end_time = 0.0;
    std::string text;
    int chapter_index = 0;
    int start = 0;
    int length = 0;
    // Set only when text-free interpolation between nearby narration anchors
    // produced the match; an absent JSON key reads as false.
    bool context_inferred = false;

    bool operator==(const SasayakiMatch&) const = default;
};

struct SasayakiMatchData {
    std::vector<SasayakiMatch> matches;
    int unmatched = 0;

    bool operator==(const SasayakiMatchData&) const = default;
};

struct SasayakiPlaybackData {
    double last_position = 0.0;
    double delay = 0.0;
    float rate = 1.0F;
    std::optional<QByteArray> audio_bookmark;

    bool operator==(const SasayakiPlaybackData&) const = default;
};

// A chapter whose end is unknown has no value instead of a sentinel.
struct SasayakiAudiobookChapter {
    int id = 0;
    std::string title;
    double start_time = 0.0;
    std::optional<double> end_time;

    bool operator==(const SasayakiAudiobookChapter&) const = default;
};

// Every value is optional, and artworkData is the item payload exactly as
// stored (no image decoding).
struct SasayakiAudiobookMetadata {
    std::optional<std::string> title;
    std::optional<std::string> artist;
    std::optional<QByteArray> artwork_data;

    bool operator==(const SasayakiAudiobookMetadata&) const = default;
};

// The match's start over the chapter's character count, clamped to 0...1; an
// unknown count (zero or negative) reads as 0.
double reader_progress(const SasayakiMatch& match, int chapter_character_count);

// sasayaki_match.json
std::optional<SasayakiMatchData> match_data_from_json(const QJsonDocument& document);
QJsonDocument match_data_to_json(const SasayakiMatchData& data);

// sasayaki_playback.json
std::optional<SasayakiPlaybackData> playback_data_from_json(const QJsonDocument& document);
QJsonDocument playback_data_to_json(const SasayakiPlaybackData& data);

}  // namespace niratan::sasayaki
