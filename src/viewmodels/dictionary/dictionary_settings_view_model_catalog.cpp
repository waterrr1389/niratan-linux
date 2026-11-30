// SPDX-License-Identifier: GPL-3.0-or-later

#include "dictionary_settings_view_model_catalog.h"

#include <algorithm>
#include <utility>

#include "services/dictionary/dictionary_config_store.h"
#include "services/storage/app_paths.h"

namespace niratan::viewmodels::dictionary_settings {

const std::vector<niratan::dictionary::DictionaryInfo>&
list_for(const Lists& lists, niratan::dictionary::DictionaryType type) {
    using niratan::dictionary::DictionaryType;
    switch (type) {
        case DictionaryType::term:
            return lists.term_dictionaries;
        case DictionaryType::frequency:
            return lists.frequency_dictionaries;
        case DictionaryType::pitch:
            return lists.pitch_dictionaries;
        case DictionaryType::kanji:
            return lists.kanji_dictionaries;
    }
    return lists.term_dictionaries;
}

std::vector<niratan::dictionary::DictionaryInfo>&
mutable_list_for(Lists& lists, niratan::dictionary::DictionaryType type) {
    using niratan::dictionary::DictionaryType;
    switch (type) {
        case DictionaryType::term:
            return lists.term_dictionaries;
        case DictionaryType::frequency:
            return lists.frequency_dictionaries;
        case DictionaryType::pitch:
            return lists.pitch_dictionaries;
        case DictionaryType::kanji:
            return lists.kanji_dictionaries;
    }
    return lists.term_dictionaries;
}

namespace {

void resolve_lists(Context& context,
                   std::span<const niratan::dictionary::DictionaryRecommendation> recommendations) {
    using niratan::dictionary::DictionaryStore;
    using niratan::dictionary::DictionaryType;
    const DictionaryStore store(niratan::storage::dictionaries_root());
    for (const auto type : {DictionaryType::term, DictionaryType::frequency, DictionaryType::pitch,
                            DictionaryType::kanji}) {
        std::vector<niratan::dictionary::DictionaryIndex> indexes;
        auto installed = store.installed(type, &indexes);
        for (std::size_t i = 0; i < installed.size(); ++i) {
            if (auto index =
                    niratan::dictionary::update_capable_index(indexes[i], type, recommendations)) {
                context.updatable.push_back({type, installed[i], std::move(*index)});
            }
        }
        auto& resolved = mutable_list_for(context.lists, type);
        resolved = niratan::dictionary::resolved_dictionary_list(installed, context.config, type,
                                                                 context.default_profile);
        if (type == DictionaryType::term) {
            for (const auto& term : resolved) {
                const auto source = std::ranges::find(installed, term.path,
                                                      &niratan::dictionary::DictionaryInfo::path);
                if (source != installed.end()) {
                    context.term_titles.push_back(indexes[source - installed.begin()].title);
                }
            }
        }
    }
}

}  // namespace

std::optional<Context>
load_context(std::span<const niratan::dictionary::DictionaryRecommendation> recommendations) {
    std::optional<niratan::profiles::ProfileRepository> repository =
        niratan::profiles::ProfileRepository::at_data_root();
    if (!repository.has_value()) {
        return std::nullopt;
    }
    const niratan::profiles::HoshiProfile profile = repository->active_profile();
    const bool default_profile = profile.id == repository->index().default_profile_id;

    std::optional<niratan::dictionary::DictionaryConfig> config;
    if (const auto directory = repository->profile_directory(profile.id)) {
        config = niratan::dictionary::load_dictionary_config(*directory / "dictionary_config.json");
    }

    Context context{
        std::move(*repository), profile, default_profile, std::move(config), {}, {}, {}};
    resolve_lists(context, recommendations);
    return context;
}

}  // namespace niratan::viewmodels::dictionary_settings
