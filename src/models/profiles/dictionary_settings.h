// SPDX-License-Identifier: GPL-3.0-or-later
//
// The dictionary lookup settings stored per profile in
// dictionary_settings.json, and the fallbacks applied to them.
//
// Optional properties stay optional: documents written before a setting
// existed omit them, and the applied value then falls back in
// resolved_dictionary_settings(). The codec requires the non-optional keys and
// accepts a missing optional key as empty.
//
// Keys and JSON types, in stored declaration order:
//
//   dictionaryTabDefault        Bool
//   scanNonJapaneseText         Bool
//   maxResults                  Int
//   scanLength                  Int
//   collapseMode                String, one of "Expand All", "Collapse All",
//                               "Custom"; another string decodes unchanged
//   expandFirstDictionary       Bool
//   twoColumnLayout             Bool, optional
//   compactGlossaries           Bool
//   showExpressionTags          Bool
//   harmonicFrequency           Bool
//   deduplicatePitchAccents     Bool
//   compactPitchAccents         Bool
//   customCSS                   String
//   frequencySortOrder          String, optional, one of "Auto", "Ascending",
//                               "Descending"; another string decodes unchanged
//   frequencySortDictionary     String, optional
//   searchTextSize              Int, optional
//
// The defaults fill some optional properties explicitly, so an empty optional
// means the key was absent from a stored document, not that the default is
// empty. The view's stepper ranges are not part of the stored shape. An Int
// key must be a whole JSON number representable as int; otherwise the codec
// rejects the document.

#pragma once

#include <QJsonDocument>

#include <optional>
#include <string>

namespace niratan::profiles {

struct DictionaryProfileSettings {
    bool dictionary_tab_default = false;
    bool scan_non_japanese_text = true;
    int max_results = 16;
    int scan_length = 16;
    std::string collapse_mode = "Expand All";
    bool expand_first_dictionary = false;
    std::optional<bool> two_column_layout;
    bool compact_glossaries = true;
    bool show_expression_tags = false;
    bool harmonic_frequency = false;
    bool deduplicate_pitch_accents = false;
    bool compact_pitch_accents = true;
    std::string custom_css;
    std::optional<std::string> frequency_sort_order;
    std::optional<std::string> frequency_sort_dictionary;
    std::optional<int> search_text_size;

    bool operator==(const DictionaryProfileSettings&) const = default;
};

// What the store writes when a profile has no dictionary_settings.json yet. The
// optional properties the defaults set are engaged here.
DictionaryProfileSettings default_dictionary_settings();

// The settings as applied: every optional filled, and an unrecognised
// collapseMode or frequencySortOrder replaced by its default. A present
// optional keeps its value even when false, 0 or empty; only an empty one is
// replaced. The stored document is unchanged; only the applied value is
// derived.
DictionaryProfileSettings resolved_dictionary_settings(const DictionaryProfileSettings& settings);

// nullopt when a required key is missing or wrongly typed, or when the document
// is not an object. Missing or null optional keys stay empty.
std::optional<DictionaryProfileSettings>
dictionary_settings_from_json(const QJsonDocument& document);

QJsonDocument dictionary_settings_to_json(const DictionaryProfileSettings& settings);

}  // namespace niratan::profiles
