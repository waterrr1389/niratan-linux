// SPDX-License-Identifier: GPL-3.0-or-later

#include "dictionary_settings_view_model_state.h"

#include <QFutureWatcher>
#include <QPromise>
#include <QStringList>
#include <QThreadPool>
#include <QUrl>
#include <QVariantMap>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "models/dictionary/dictionary_config.h"
#include "models/dictionary/dictionary_recommendation.h"
#include "models/profiles/content_language.h"
#include "services/dictionary/dictionary_config_store.h"
#include "services/dictionary/dictionary_store.h"
#include "services/storage/app_paths.h"

namespace niratan::viewmodels {
namespace {

using niratan::anki::DictionaryCategory;
using niratan::dictionary::DictionaryConfig;
using niratan::dictionary::DictionaryEntry;
using niratan::dictionary::DictionaryInfo;
using niratan::dictionary::DictionaryStore;
using niratan::dictionary::DictionaryType;
using niratan::profiles::ContentLanguage;

QString type_text(DictionaryType type) {
    const std::string_view name = dictionary::dictionary_type_name(type);
    return QString::fromLatin1(name.data(), static_cast<qsizetype>(name.size()));
}

std::optional<DictionaryType> type_from(const QString& text) {
    if (text == QStringLiteral("Term")) {
        return DictionaryType::term;
    }
    if (text == QStringLiteral("Frequency")) {
        return DictionaryType::frequency;
    }
    if (text == QStringLiteral("Pitch")) {
        return DictionaryType::pitch;
    }
    if (text == QStringLiteral("Kanji")) {
        return DictionaryType::kanji;
    }
    return std::nullopt;
}

QString category_text(DictionaryCategory category) {
    switch (category) {
        case DictionaryCategory::none:
            return QStringLiteral("none");
        case DictionaryCategory::monolingual:
            return QStringLiteral("monolingual");
        case DictionaryCategory::bilingual:
            return QStringLiteral("bilingual");
        case DictionaryCategory::exclude:
            return QStringLiteral("exclude");
    }
    return QStringLiteral("none");
}

std::optional<DictionaryCategory> category_from(const QString& text) {
    if (text == QStringLiteral("none")) {
        return DictionaryCategory::none;
    }
    if (text == QStringLiteral("monolingual")) {
        return DictionaryCategory::monolingual;
    }
    if (text == QStringLiteral("bilingual")) {
        return DictionaryCategory::bilingual;
    }
    if (text == QStringLiteral("exclude")) {
        return DictionaryCategory::exclude;
    }
    return std::nullopt;
}

using dictionary_settings::Context;
using dictionary_settings::list_for;
using dictionary_settings::Lists;
using dictionary_settings::load_context;
using dictionary_settings::mutable_list_for;

QVariantList rows_for(const std::vector<DictionaryInfo>& dictionaries) {
    QVariantList rows;
    rows.reserve(static_cast<qsizetype>(dictionaries.size()));
    for (const DictionaryInfo& dictionary : dictionaries) {
        QVariantMap row;
        row.insert(QStringLiteral("title"), QString::fromStdString(dictionary.title));
        row.insert(QStringLiteral("enabled"), dictionary.is_enabled);
        row.insert(QStringLiteral("category"), category_text(dictionary.category));
        rows.append(row);
    }
    return rows;
}

QStringList frequency_titles_for(const std::vector<DictionaryInfo>& dictionaries) {
    QStringList titles;
    for (const DictionaryInfo& dictionary : dictionaries) {
        if (dictionary.is_enabled) {
            titles.append(QString::fromStdString(dictionary.title));
        }
    }
    return titles;
}

QVariantList
recommended_for(ContentLanguage language,
                const std::vector<dictionary::DictionaryRecommendation>& recommendations) {
    QVariantList recommended;
    for (const auto& entry : recommendations) {
        if (entry.language != language) {
            continue;
        }
        QVariantMap map;
        map.insert(QStringLiteral("id"), QString::fromStdString(entry.id));
        map.insert(QStringLiteral("name"), QString::fromStdString(entry.name));
        map.insert(QStringLiteral("type"), type_text(entry.type));
        const std::string_view language_id = profiles::language_id(entry.language);
        map.insert(
            QStringLiteral("language"),
            QString::fromLatin1(language_id.data(), static_cast<qsizetype>(language_id.size())));
        map.insert(QStringLiteral("indexUrl"),
                   entry.index_url.has_value() ? QString::fromStdString(*entry.index_url)
                                               : QString());
        map.insert(QStringLiteral("downloadUrl"),
                   entry.download_url.has_value() ? QString::fromStdString(*entry.download_url)
                                                  : QString());
        recommended.append(map);
    }
    return recommended;
}

std::vector<DictionaryEntry> entries_for(const std::vector<DictionaryInfo>& dictionaries) {
    std::vector<DictionaryEntry> entries;
    entries.reserve(dictionaries.size());
    for (const DictionaryInfo& dictionary : dictionaries) {
        entries.push_back(DictionaryEntry{dictionary.title, dictionary.is_enabled, dictionary.order,
                                          dictionary.category});
    }
    return entries;
}

bool save_lists(const Context& context, const Lists& lists) {
    const auto directory = context.repository.profile_directory(context.profile.id);
    if (!directory.has_value()) {
        return false;
    }
    DictionaryConfig config;
    config.term_dictionaries = entries_for(lists.term_dictionaries);
    config.frequency_dictionaries = entries_for(lists.frequency_dictionaries);
    config.pitch_dictionaries = entries_for(lists.pitch_dictionaries);
    // saveDictionaryConfig always writes the kanji array.
    config.kanji_dictionaries = entries_for(lists.kanji_dictionaries);
    return dictionary::save_dictionary_config(*directory / "dictionary_config.json", config);
}

void renumber(std::vector<DictionaryInfo>& dictionaries) {
    for (std::size_t index = 0; index < dictionaries.size(); ++index) {
        dictionaries[index].order = static_cast<std::int64_t>(index);
    }
}

dictionary_settings::CatalogRows
load_rows(const QString& type,
          const std::vector<dictionary::DictionaryRecommendation>& recommendations) {
    dictionary_settings::CatalogRows result;
    auto context = load_context(recommendations);
    if (!context.has_value()) {
        return result;
    }
    const std::optional<DictionaryType> selected = type_from(type);
    result.rows = rows_for(list_for(context->lists, selected.value_or(DictionaryType::term)));
    result.recommended = recommended_for(context->profile.language(), recommendations);
    result.frequency_titles = frequency_titles_for(context->lists.frequency_dictionaries);
    for (const auto& title : context->term_titles) {
        result.term_titles.push_back(QString::fromStdString(title));
    }
    if (const auto directory = context->repository.profile_directory(context->profile.id)) {
        for (const auto& title :
             dictionary::load_collapsed_dictionaries(*directory / "collapsed.json")) {
            result.collapsed_titles.push_back(QString::fromStdString(title));
        }
    }
    result.updatable = std::move(context->updatable);
    return result;
}

}  // namespace

QString dictionary_settings::update_type_text(DictionaryType type) {
    return type_text(type);
}

bool dictionary_settings::save_catalog_lists(const Context& context, const Lists& lists) {
    return save_lists(context, lists);
}

void dictionary_settings::enable_imported_titles(const std::set<std::string>& titles) {
    if (auto context = load_context()) {
        for (const auto type : {DictionaryType::term, DictionaryType::frequency,
                                DictionaryType::pitch, DictionaryType::kanji}) {
            for (auto& dictionary : mutable_list_for(context->lists, type)) {
                if (titles.contains(dictionary.title)) {
                    dictionary.is_enabled = true;
                }
            }
        }
        save_lists(*context, context->lists);
    }
}

void DictionarySettingsViewModel::State::reload() {
    ++load_generation;
    catalog = load_rows(dictionary_type, recommendations);
}

DictionarySettingsViewModel::DictionarySettingsViewModel(QObject* parent)
    : DictionarySettingsViewModel(dictionary::dictionary_recommendations(), parent) {}

DictionarySettingsViewModel::DictionarySettingsViewModel(
    std::vector<dictionary::DictionaryRecommendation> recommendations, QObject* parent)
    : QObject(parent), state_(std::make_unique<State>()) {
    state_->recommendations = std::move(recommendations);
}

DictionarySettingsViewModel::~DictionarySettingsViewModel() = default;

QString DictionarySettingsViewModel::dictionary_type() const {
    return state_->dictionary_type;
}

QVariantList DictionarySettingsViewModel::rows() const {
    return state_->catalog.rows;
}

QVariantList DictionarySettingsViewModel::recommended() const {
    return state_->catalog.recommended;
}

QStringList DictionarySettingsViewModel::frequencyDictionaryTitles() const {
    return state_->catalog.frequency_titles;
}

QString DictionarySettingsViewModel::error() const {
    return state_->error;
}

void DictionarySettingsViewModel::openAsync() {
    if (!state_->error.isEmpty()) {
        state_->error.clear();
        emit errorChanged();
    }
    using Result = dictionary_settings::CatalogRows;
    const QString type = state_->dictionary_type;
    const quint64 generation = ++state_->load_generation;
    auto* watcher = new QFutureWatcher<Result>(this);
    connect(watcher, &QFutureWatcher<Result>::finished, this, [this, watcher, generation] {
        watcher->deleteLater();
        if (generation != state_->load_generation) {
            return;
        }
        state_->catalog = watcher->result();
        emit rowsChanged();
    });
    QPromise<Result> promise;
    watcher->setFuture(promise.future());
    QThreadPool::globalInstance()->start(
        [work = std::move(promise), type, recommendations = state_->recommendations]() mutable {
            work.start();
            work.addResult(load_rows(type, recommendations));
            work.finish();
        });
}

void DictionarySettingsViewModel::refresh() {
    if (!state_->error.isEmpty()) {
        state_->error.clear();
        emit errorChanged();
    }
    state_->reload();
    emit rowsChanged();
}

void DictionarySettingsViewModel::selectType(const QString& type) {
    const std::optional<DictionaryType> parsed = type_from(type);
    if (!parsed.has_value()) {
        return;
    }
    state_->dictionary_type = type_text(*parsed);
    state_->reload();
    emit rowsChanged();
}

void DictionarySettingsViewModel::setEnabled(const QString& title, bool enabled) {
    std::optional<Context> context = load_context();
    const std::optional<DictionaryType> type = type_from(state_->dictionary_type);
    if (!context.has_value() || !type.has_value()) {
        return;
    }
    std::vector<DictionaryInfo>& dictionaries = mutable_list_for(context->lists, *type);
    const auto found = std::ranges::find_if(dictionaries, [&title](const DictionaryInfo& info) {
        return QString::fromStdString(info.title) == title;
    });
    if (found == dictionaries.end()) {
        return;
    }
    found->is_enabled = enabled;
    save_lists(*context, context->lists);
    state_->reload();
    emit rowsChanged();
}

void DictionarySettingsViewModel::setCategory(const QString& title, const QString& category) {
    if (type_from(state_->dictionary_type) != DictionaryType::term) {
        return;
    }
    const std::optional<DictionaryCategory> parsed = category_from(category);
    std::optional<Context> context = load_context();
    if (!context.has_value() || !parsed.has_value()) {
        return;
    }
    std::vector<DictionaryInfo>& dictionaries = context->lists.term_dictionaries;
    const auto found = std::ranges::find_if(dictionaries, [&title](const DictionaryInfo& info) {
        return QString::fromStdString(info.title) == title;
    });
    if (found == dictionaries.end()) {
        return;
    }
    found->category = *parsed;
    save_lists(*context, context->lists);
    state_->reload();
    emit rowsChanged();
}

void DictionarySettingsViewModel::move(const QString& title, const QString& target_title) {
    std::optional<Context> context = load_context();
    const std::optional<DictionaryType> type = type_from(state_->dictionary_type);
    if (!context.has_value() || !type.has_value()) {
        return;
    }
    std::vector<DictionaryInfo>& dictionaries = mutable_list_for(context->lists, *type);
    const auto source = std::ranges::find_if(dictionaries, [&title](const DictionaryInfo& info) {
        return QString::fromStdString(info.title) == title;
    });
    const auto target =
        std::ranges::find_if(dictionaries, [&target_title](const DictionaryInfo& info) {
            return QString::fromStdString(info.title) == target_title;
        });
    if (source == dictionaries.end() || target == dictionaries.end() || source == target) {
        return;
    }
    const auto source_index = static_cast<std::int64_t>(source - dictionaries.begin());
    const auto target_index = static_cast<std::int64_t>(target - dictionaries.begin());
    // DictionaryReorder.destinationOffset: a target after the source means
    // insert after it, before it otherwise.
    const std::int64_t destination = target_index > source_index ? target_index + 1 : target_index;
    DictionaryInfo moved = std::move(*source);
    dictionaries.erase(dictionaries.begin() + source_index);
    const auto insert_at =
        static_cast<std::ptrdiff_t>(destination > source_index ? destination - 1 : destination);
    dictionaries.insert(dictionaries.begin() + insert_at, std::move(moved));
    renumber(dictionaries);
    save_lists(*context, context->lists);
    state_->reload();
    emit rowsChanged();
}

void DictionarySettingsViewModel::remove(const QString& title) {
    std::optional<Context> context = load_context();
    const std::optional<DictionaryType> type = type_from(state_->dictionary_type);
    if (!context.has_value() || !type.has_value()) {
        return;
    }
    std::vector<DictionaryInfo>& dictionaries = mutable_list_for(context->lists, *type);
    const auto found = std::ranges::find_if(dictionaries, [&title](const DictionaryInfo& info) {
        return QString::fromStdString(info.title) == title;
    });
    if (found == dictionaries.end()) {
        return;
    }

    context->repository.remove_dictionary_references(title.toStdString(), title.toStdString());
    DictionaryStore(niratan::storage::dictionaries_root()).remove(*type, title.toStdString());
    dictionaries.erase(found);
    renumber(dictionaries);
    save_lists(*context, context->lists);
    state_->reload();
    emit rowsChanged();
}

void DictionarySettingsViewModel::importFiles(const QVariantList& urls) {
    if (state_->operation != State::Operation::idle) {
        return;
    }
    state_->start(*this, State::Operation::importing);
    std::set<std::string> imported_titles;
    QStringList failed;
    const DictionaryStore store(niratan::storage::dictionaries_root());

    for (const QVariant& value : urls) {
        const QUrl url = value.toUrl();
        const QString file_name = url.fileName();
        state_->statusText(*this, tr("Importing %1").arg(file_name));
        if (!url.isLocalFile() || url.toLocalFile().isEmpty()) {
            failed.append(file_name);
            continue;
        }
        const std::string path = url.toLocalFile().toStdString();
        const dictionary::ImportOutcome outcome = store.import_zip(path);
        if (!outcome.ok) {
            QString failure = file_name;
            if (!outcome.error.empty()) {
                failure += QStringLiteral(": ") + QString::fromStdString(outcome.error);
            }
            failed.append(failure);
            continue;
        }
        if (!outcome.directory.empty()) {
            imported_titles.insert(outcome.directory.filename().string());
        }
    }

    if (!imported_titles.empty()) {
        dictionary_settings::enable_imported_titles(imported_titles);
        state_->reload();
        emit rowsChanged();
    }

    QString error;
    if (imported_titles.empty()) {
        error = failed.isEmpty() ? tr("Failed to import dictionary")
                                 : tr("Failed to import dictionary:\n%1").arg(failed.join('\n'));
    } else if (!failed.isEmpty()) {
        error = tr("Some dictionaries could not be imported:\n%1").arg(failed.join('\n'));
    }
    state_->finish(*this, std::move(error));
}

}  // namespace niratan::viewmodels
