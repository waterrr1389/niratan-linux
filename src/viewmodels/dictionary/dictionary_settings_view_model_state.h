// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "dictionary_settings_view_model.h"
#include "dictionary_settings_view_model_catalog.h"

#include <QPointer>

#include <functional>
#include <set>
#include <string>

#include "services/dictionary/dictionary_download.h"

namespace niratan::viewmodels {

namespace dictionary_settings {

struct CatalogRows {
    QVariantList rows;
    QVariantList recommended;
    QStringList frequency_titles;
    QStringList term_titles;
    QStringList collapsed_titles;
    std::vector<Context::Update> updatable;
};

QString update_type_text(niratan::dictionary::DictionaryType type);
bool save_catalog_lists(const Context& context, const Lists& lists);
void enable_imported_titles(const std::set<std::string>& titles);

}  // namespace dictionary_settings

struct DictionarySettingsViewModel::State {
    using Update = dictionary_settings::Context::Update;
    enum class Operation { idle, importing, checking, updating };

    QString dictionary_type = QStringLiteral("Term");
    dictionary_settings::CatalogRows catalog;
    std::vector<dictionary::DictionaryRecommendation> recommendations;
    std::vector<Update> candidates;
    std::vector<Update> selected_updates;
    QString error;
    QString status;
    Operation operation = Operation::idle;
    quint64 load_generation = 0;
    dictionary::DictionaryDownload network;

    void reload();
    void statusText(DictionarySettingsViewModel& model, QString text);
    void start(DictionarySettingsViewModel& model, Operation kind);
    void finish(DictionarySettingsViewModel& model, QString failure);
    void downloadNext(DictionarySettingsViewModel& model,
                      std::vector<dictionary::DictionaryRecommendation> remaining,
                      std::set<std::string> imported, QStringList failed);
    // Goes on without the model once its page is left.
    static void importNext(QPointer<DictionarySettingsViewModel> model, QVariantList remaining,
                           std::set<std::string> imported, QStringList failed);
    void checkNext(DictionarySettingsViewModel& model, std::vector<Update> remaining,
                   std::vector<Update> found, QStringList failed);
    void updateNext(DictionarySettingsViewModel& model, std::vector<Update> remaining,
                    QStringList failed, bool any_successful);
};

}  // namespace niratan::viewmodels
