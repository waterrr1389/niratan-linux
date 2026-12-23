// SPDX-License-Identifier: GPL-3.0-or-later
//
// Replaces the handlebars of one card field mapping with their values.
// {furigana} follows Hoshi Reader ebb85c7 and the {popup-selection-text}
// fallback Hoshi Reader b087375.
//
// Handlebars are found with the pattern {.*?}: from each '{' the shortest run
// up to the next '}' that holds no line break. A '{' without such a '}' is
// plain text. Matches do not overlap, so "{{a}" is one handlebar named
// "{{a}". Text outside matches is copied unchanged. A handlebar with no value
// source, known or not, becomes an empty string.
//
// Values: content keys come from miningContent in popup_mining.js.
//   {expression} expression, {reading} reading, {furigana} furigana,
//   {furigana-plain} furiganaPlain, {glossary} glossary, {glossary-first}
//   glossaryFirst, {frequencies} frequenciesHtml, {frequency-harmonic-rank}
//   freqHarmonicRank, {pitch-accent-positions} pitchPositions,
//   {pitch-accent-categories} pitchCategories, {phonetic-transcriptions}
//   phoneticTranscriptions, {audio} audio. A missing key is empty.
//   - {popup-selection-text} is content popupSelectionText when it is not
//     empty. Otherwise popup_selection_text_fallback is resolved as one
//     handlebar on the same context, content and glossaries, as a field
//     holding exactly that handlebar would be, except that {selected-glossary},
//     {selected-glossary-brief}, {selected-glossary-no-dictionary} and
//     {popup-selection-text} give empty. The fallback is not a template: text
//     around a handlebar, or two handlebars, give empty. A fallback starting
//     with "{single-glossary-" drops its last character as the closing brace
//     without checking it.
//   - The -brief variants of {glossary} and {glossary-first} apply
//     strip_glossary_headers, the -no-dictionary variants strip_dictionary_name.
//   - {sentence} is the context sentence with every occurrence of content
//     "matched" wrapped in <b></b>. Without "matched", or with an empty one,
//     it is the sentence unchanged.
//   - {cloze-prefix}, {cloze-body} and {cloze-suffix} split the context
//     sentence around the first occurrence of content "matched": the text
//     before it, the occurrence, and the text after it. Without "matched", with
//     an empty one or when it does not occur, the prefix is the whole sentence
//     and the body and suffix are empty. Yomitan splits at the lookup's offset
//     in the sentence instead, which the context does not carry, and without a
//     sentence its parts are all empty.
//   - {document-title} is the title, or empty.
//   - {single-glossary-NAME} is the single glossary whose dictionary title is
//     NAME, else the first, in title order, whose Yomitan marker name is NAME.
//     An installed dictionary titled NAME without an entry gives empty.
//     The marker name is Yomitan's getKebabCase of the title (anki-template-
//     util.js): whitespace and '_' become '-', characters other than letters,
//     numbers and '-' are dropped, runs of '-' collapse, a leading and a
//     trailing '-' are removed and the rest is lowercased, so "OALDPE10" is
//     also found as "oaldpe10". NAME ending in "-brief" or "-no-dictionary"
//     looks up the name without that suffix and applies the matching strip;
//     "-brief" is tested first. Missing is empty.
//   - {selected-glossary} is single_glossaries[content selectedDictionary],
//     with the key "" when selectedDictionary is missing. The -fallback
//     variants use content glossaryFirst (or empty) only when the key is
//     absent; a present empty glossary stays empty. The names are
//     {selected-glossary}, {selected-glossary-fallback},
//     {selected-glossary-brief}, {selected-glossary-brief-fallback},
//     {selected-glossary-no-dictionary} and
//     {selected-glossary-no-dictionary-fallback}: brief strips headers and
//     no-dictionary strips the dictionary name. "-fallback" is never followed
//     by a strip suffix, so {selected-glossary-fallback-brief} is empty.
//   - {monolingual-definition}, {bilingual-definition} and their fallback
//     variants take the first dictionary of that category, in the order given,
//     whose single glossary exists and is not empty. The fallback variants try
//     the other category when none does, once. -brief and -no-dictionary
//     strip the result.
//   - {book-cover} is the video screenshot value for a video, otherwise
//     cover_url. {sasayaki-audio} is the video audio clip value for a video,
//     otherwise sasayaki_audio_url.
//   - {video-file-name}, {video-timestamp}, {video-cue-start},
//     {video-cue-end}, {video-subtitle}, {video-previous-subtitle},
//     {video-next-subtitle}, {video-screenshot}, {video-audio-clip} are empty
//     without a video. Timestamps are video_timestamp of the cue start or end.
//     The screenshot and audio clip value is the file name, else the path,
//     else empty.
//
// video_timestamp formats h:mm:ss.mmm from seconds rounded to whole
// milliseconds, half away from zero, and clamps negatives to zero.

#pragma once

#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "models/anki/mining_context.h"

namespace niratan::anki {

using Strings = std::map<std::string, std::string, std::less<>>;

std::string video_timestamp(double seconds);

// Yomitan's getKebabCase (anki-template-util.js), which names the
// {single-glossary-...} marker of a dictionary title. Lowercasing follows
// JavaScript's toLowerCase, including the final sigma.
std::string yomitan_kebab_case(std::string_view text);

// field_content with every {single-glossary-NAME} handlebar that names
// old_title renamed to new_title, keeping its -brief or -no-dictionary
// suffix: NAME equal to old_title becomes new_title, otherwise NAME equal to
// the marker name of old_title becomes the marker name of new_title.
// Handlebars are found and split as render_field does, in one pass, and all
// other text is unchanged.
std::string rename_single_glossary(std::string_view field_content, std::string_view old_title,
                                   std::string_view new_title);

// popup_selection_text_fallback is AnkiSettings::popup_selection_text_fallback,
// passed through unvalidated.
std::string render_field(std::string_view field_content, const MiningContext& context,
                         const Strings& content, const Strings& single_glossaries,
                         const std::vector<TermDictionary>& dictionaries,
                         std::string_view popup_selection_text_fallback = {});

}  // namespace niratan::anki
