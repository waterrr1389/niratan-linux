// SPDX-License-Identifier: GPL-3.0-or-later
//
// Models/Dictionary.swift: DictionaryIndex, DictionaryUpdateAvailability and
// DictionaryUpdateSourceResolver. All six fields are required. Local index
// URLs win; otherwise the first same-type matching recommendation wins.
// Title matching uses Qt Unicode case folding and combining-mark removal.

#pragma once

#include <QByteArray>

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "models/dictionary/dictionary_recommendation.h"

namespace niratan::dictionary {

struct DictionaryIndex {
    std::string title;
    std::int64_t format = 0;
    std::string revision;
    bool is_updatable = false;
    std::string index_url;
    std::string download_url;

    bool operator==(const DictionaryIndex&) const = default;
};

std::optional<DictionaryIndex> decode_dictionary_index(const QByteArray& bytes);
QByteArray encode_dictionary_index(const DictionaryIndex& index);
bool should_offer_update(std::string_view local_revision, std::string_view remote_revision);
std::optional<DictionaryIndex> update_capable_index(
    const DictionaryIndex& index, DictionaryType type,
    std::span<const DictionaryRecommendation> recommendations = dictionary_recommendations());

}  // namespace niratan::dictionary
