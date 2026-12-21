// SPDX-License-Identifier: GPL-3.0-or-later
//
// Based on Niratan-win's PopupHtmlGenerator.
// The shell inlines the popup stylesheet and scripts and assigns the globals
// the script reads before it runs: lookup entries, dictionary styles, the
// display settings, audio sources and the theme colors. The markup uses the
// same ids and classes as the Yomitan-derived popup (popup-viewport,
// popup-error, entries-container, overlay) and the theme variables
// --background-color and --text-color from popup.css.
//
// Script order: the globals (including scanNonJapaneseText, scanLength,
// kanjiLookupEnabled and twoColumnLayout), then selection.js, then the
// window.hoshiSelection.language assignment with the profile's language id,
// then the popup bundle. Every inline script carries the same per-document nonce. The
// collapse and exclude sets travel in the globals script:
// window.collapsedDictionaries is filled only for Custom mode and
// window.excludedDictionaries in every mode.
//
// Values are embedded as JSON in a script context. "</" inside serialized
// data is written as "<\/" so a glossary cannot close the script element;
// the JSON meaning is unchanged. Strings are UTF-8. The stylesheet and script
// texts are trusted application assets and are inserted unchanged.
// Only scripts carrying the shell's per-document nonce can run.
//
// The dictionary page passes an optional query source and its text size. When
// the query source is set, #entries-container starts with a
// dictionary-query-source div sized by search_text_size and its divider, and
// the globals script assigns the query to window.dictionaryQuerySource; the
// script fills the heading text. When it is absent, neither the markup nor the
// assignment is written, which keeps the reader and video documents unchanged.

#pragma once

#include <QJsonArray>
#include <QJsonObject>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "models/dictionary/audio_source.h"

namespace niratan::dictionary {

struct PopupDisplaySettings {
    std::string content_language_id = "ja";
    int max_results = 16;
    int scan_length = 16;
    // Read by selection.js.
    bool scan_non_japanese_text = true;
    // There is no kanji lookup.
    bool kanji_lookup_enabled = false;
    // "Expand All", "Collapse All" or "Custom".
    std::string collapse_mode = "Expand All";
    bool expand_first_dictionary = false;
    bool two_column_layout = false;
    // Titles the popup starts collapsed. Only Custom mode carries them; the
    // other modes get [].
    std::vector<std::string> collapsed_dictionaries;
    // Titles of the resolved term dictionaries whose category is exclude, in
    // list order, in every collapse mode.
    std::vector<std::string> excluded_dictionaries;
    bool compact_glossaries = true;
    bool show_expression_tags = false;
    bool harmonic_frequency = false;
    bool deduplicate_pitch_accents = false;
    bool compact_pitch_accents = true;
    std::string custom_css;
    // Zero when swipe-to-dismiss is off.
    int swipe_threshold = 0;
    // Absent for the reader and video popup documents.
    std::optional<std::string> query_source;
    // The query heading's pixel size.
    int search_text_size = 26;
};

struct PopupAudioSettings {
    // Enabled source URLs and their names, in list order.
    std::vector<std::string> sources;
    std::vector<std::string> source_names;
    // The profile's preferred recording, window.preferredRecording as
    // {source, kind}, or null.
    std::optional<PreferredRecording> preferred_recording;
    bool autoplay = false;
    // "interrupt", "duck" or "mix".
    std::string playback_mode = "interrupt";
};

struct PopupMiningSettings {
    bool needs_audio = false;
    bool allow_dupes = false;
    bool use_anki_connect = true;
    bool embed_media = false;
    bool compact_glossaries = false;
};

struct PopupTheme {
    bool dark = false;
    // "#RRGGBB" colors applied to --background-color and --text-color.
    std::string background = "#FFFFFF";
    std::string text = "#000000";
    // "#RRGGBB" for links and markers; empty keeps the stylesheet's blues.
    std::string accent;
};

struct PopupConfig {
    PopupDisplaySettings display;
    PopupAudioSettings audio;
    PopupMiningSettings mining;
    PopupTheme theme;
};

// A script that gives an open popup document another theme, as if it had been
// generated with it.
std::string popup_theme_script(const PopupTheme& theme);

// selection_js runs before the language assignment; the popup bundle runs last.
std::string popup_shell_html(const QJsonArray& entries, const QJsonObject& dictionary_styles,
                             const PopupConfig& config, std::string_view css,
                             std::string_view selection_js, std::string_view js);

}  // namespace niratan::dictionary
