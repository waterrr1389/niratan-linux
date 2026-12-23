// SPDX-License-Identifier: GPL-3.0-or-later

#include "dictionary_settings_view_model_state.h"

#include <QDateTime>
#include <QFutureWatcher>
#include <QLocale>
#include <QPromise>
#include <QThreadPool>
#include <QUrl>
#include <QVariantMap>

#include <algorithm>
#include <type_traits>
#include <utility>

#include "services/anki/anki_config.h"
#include "services/anki/field_content.h"
#include "services/dictionary/dictionary_config_store.h"
#include "services/settings/global_settings.h"
#include "services/settings/settings_store.h"
#include "services/storage/app_paths.h"

namespace niratan::viewmodels {
namespace {

using dictionary::DictionaryType;
using dictionary_settings::Context;
using dictionary_settings::update_type_text;

QString title_of(const Context::Update& entry) {
    return QString::fromStdString(entry.index.title);
}

bool same_candidate(const Context::Update& entry, const QVariant& selected) {
    const auto map = selected.toMap();
    return map.value(QStringLiteral("title")).toString() == title_of(entry) &&
        map.value(QStringLiteral("type")).toString() == update_type_text(entry.type);
}

QUrl url_from(const std::string& url) {
    return QUrl(QString::fromStdString(url), QUrl::StrictMode);
}

void rename_profile_values(const Context& context, DictionaryType type, const std::string& old,
                           const std::string& replacement) {
    if (type == DictionaryType::frequency) {
        if (auto store = settings::SettingsStore::shared()) {
            auto profile = store->active_dictionary().settings;
            if (profile.frequency_sort_dictionary == old) {
                profile.frequency_sort_dictionary = replacement;
                store->save_active_dictionary(profile);
            }
        }
    }
    // Single glossaries name term dictionaries only.
    if (type != DictionaryType::term) {
        return;
    }
    anki::AnkiConfigStore anki_config(storage::data_root(), context.repository);
    anki_config.load();
    for (auto& item : anki_config.settings().field_mappings) {
        item.second = anki::rename_single_glossary(item.second, old, replacement);
    }
    anki_config.save();
}

QString install_update(const Context::Update& entry, const dictionary::ImportOutcome& imported) {
    if (!imported.ok) {
        return QString::fromStdString(imported.error);
    }
    const auto& old = entry.info.title;
    const auto replacement = imported.directory.filename().string();
    if (replacement == old) {
        return {};
    }
    auto context = dictionary_settings::load_context();
    if (!context) {
        return QObject::tr("No active profile");
    }
    auto& rows = dictionary_settings::mutable_list_for(context->lists, entry.type);
    std::erase_if(rows, [&](const auto& row) { return row.path == imported.directory; });
    const auto position = std::ranges::find(rows, old, &dictionary::DictionaryInfo::title);
    if (position == rows.end()) {
        return QObject::tr("Dictionary is no longer installed");
    }
    const auto profile = context->repository.profile_directory(context->profile.id);
    if (!profile) {
        return QObject::tr("No active profile");
    }
    auto collapsed = dictionary::load_collapsed_dictionaries(*profile / "collapsed.json");
    dictionary::DictionaryStore store(storage::dictionaries_root());
    if (!store.remove(entry.type, old)) {
        return QObject::tr("Could not remove the old dictionary");
    }
    context->repository.remove_dictionary_references(old, entry.index.title);
    position->title = replacement;
    position->path = imported.directory;
    const bool config_saved = dictionary_settings::save_catalog_lists(*context, context->lists);
    bool collapsed_saved = true;
    if (collapsed.contains(entry.index.title)) {
        // Only term dictionaries collapse. The references removed above took
        // the title out, so another type's update puts it back.
        if (entry.type == DictionaryType::term) {
            collapsed.erase(entry.index.title);
            collapsed.insert(replacement);
        }
        collapsed_saved =
            dictionary::save_collapsed_dictionaries(*profile / "collapsed.json", collapsed);
    }
    rename_profile_values(*context, entry.type, entry.index.title, replacement);
    return config_saved && collapsed_saved ? QString{}
                                           : QObject::tr("Could not save dictionary settings");
}

template <typename Work, typename Finished>
void run_import(QObject* owner, Work work, Finished finished) {
    using Result = std::invoke_result_t<Work>;
    auto* watcher = new QFutureWatcher<Result>(owner);
    QObject::connect(watcher, &QFutureWatcher<Result>::finished, owner,
                     [watcher, finished = std::move(finished)]() mutable {
                         watcher->deleteLater();
                         finished(watcher->result());
                     });
    QPromise<Result> promise;
    watcher->setFuture(promise.future());
    QThreadPool::globalInstance()->start(
        [promise = std::move(promise), work = std::move(work)]() mutable {
            promise.start();
            promise.addResult(work());
            promise.finish();
        });
}

}  // namespace

QVariantList DictionarySettingsViewModel::updateCandidates() const {
    QVariantList result;
    for (const auto& entry : state_->candidates) {
        result.append(
            QVariantMap{{QStringLiteral("title"), title_of(entry)},
                        {QStringLiteral("revision"), QString::fromStdString(entry.index.revision)},
                        {QStringLiteral("type"), update_type_text(entry.type)}});
    }
    return result;
}

bool DictionarySettingsViewModel::hasUpdatableDictionaries() const {
    return !state_->catalog.updatable.empty();
}

bool DictionarySettingsViewModel::isImporting() const {
    return state_->operation == State::Operation::importing;
}

bool DictionarySettingsViewModel::isUpdating() const {
    return state_->operation == State::Operation::updating;
}

bool DictionarySettingsViewModel::isCheckingUpdates() const {
    return state_->operation == State::Operation::checking;
}

QString DictionarySettingsViewModel::currentImport() const {
    return state_->status;
}

QString DictionarySettingsViewModel::lastUpdate() const {
    const auto seconds = settings::GlobalSettings::at_data_root().last_dictionary_update();
    return seconds
        ? QLocale().toString(QDateTime::fromSecsSinceEpoch(*seconds), QLocale::ShortFormat)
        : tr("Never");
}

QStringList DictionarySettingsViewModel::collapsedTitles() const {
    return state_->catalog.collapsed_titles;
}

QStringList DictionarySettingsViewModel::termDictionaryTitles() const {
    return state_->catalog.term_titles;
}

void DictionarySettingsViewModel::toggleCollapsed(const QString& title) {
    auto context = dictionary_settings::load_context();
    if (!context || !std::ranges::contains(context->term_titles, title.toStdString())) {
        return;
    }
    if (const auto directory = context->repository.profile_directory(context->profile.id)) {
        const auto file = *directory / "collapsed.json";
        auto titles = dictionary::load_collapsed_dictionaries(file);
        if (!titles.erase(title.toStdString())) {
            titles.insert(title.toStdString());
        }
        if (!dictionary::save_collapsed_dictionaries(file, titles)) {
            state_->error = tr("Failed to save collapsed dictionaries");
            emit errorChanged();
        }
        state_->catalog.collapsed_titles.clear();
        for (const auto& item : titles) {
            state_->catalog.collapsed_titles.append(QString::fromStdString(item));
        }
        emit rowsChanged();
    }
}

void DictionarySettingsViewModel::State::statusText(DictionarySettingsViewModel& model,
                                                    QString text) {
    status = std::move(text);
    emit model.operationChanged();
}

void DictionarySettingsViewModel::State::start(DictionarySettingsViewModel& model, Operation kind) {
    operation = kind;
    if (!error.isEmpty()) {
        error.clear();
        emit model.errorChanged();
    }
    emit model.operationChanged();
}

void DictionarySettingsViewModel::State::finish(DictionarySettingsViewModel& model,
                                                QString failure) {
    error = std::move(failure);
    operation = Operation::idle;
    status.clear();
    emit model.operationChanged();
    emit model.errorChanged();
}

void DictionarySettingsViewModel::downloadRecommendations(const QVariantList& ids) {
    if (state_->operation != State::Operation::idle) {
        return;
    }
    const auto context = dictionary_settings::load_context();
    if (!context) {
        return;
    }
    std::vector<dictionary::DictionaryRecommendation> remaining;
    for (const auto& recommendation : state_->recommendations) {
        if (recommendation.language == context->profile.language() &&
            ids.contains(QString::fromStdString(recommendation.id))) {
            remaining.push_back(recommendation);
        }
    }
    if (!remaining.empty()) {
        state_->start(*this, State::Operation::importing);
        std::ranges::reverse(remaining);
        state_->downloadNext(*this, std::move(remaining), {});
    }
}

void DictionarySettingsViewModel::State::downloadNext(
    DictionarySettingsViewModel& model, std::vector<dictionary::DictionaryRecommendation> remaining,
    std::set<std::string> imported) {
    if (remaining.empty()) {
        dictionary_settings::enable_imported_titles(imported);
        reload();
        emit model.rowsChanged();
        finish(model, {});
        emit model.recommendationDownloadFinished();
        return;
    }
    const auto entry = std::move(remaining.back());
    remaining.pop_back();
    const auto name = QString::fromStdString(entry.name);
    statusText(model, tr("Fetching %1").arg(name));
    const auto fail = [this, &model](const QString& reason) {
        reload();
        emit model.rowsChanged();
        finish(model, tr("Failed to download dictionaries: %1").arg(reason));
        emit model.recommendationDownloadFinished();
    };
    auto download = [this, &model, name, fail, remaining = std::move(remaining),
                     imported =
                         std::move(imported)](const QUrl& url, const QString& title) mutable {
        statusText(model, tr("Downloading %1").arg(title));
        network.download(
            url,
            [this, &model, name, fail, remaining = std::move(remaining),
             imported = std::move(imported)](dictionary::DictionaryDownload::Archive archive,
                                             const QString& error) mutable {
                if (!error.isEmpty()) {
                    fail(error);
                    return;
                }
                statusText(model, tr("Importing %1").arg(name));
                run_import(
                    &model,
                    [archive = std::move(archive)] {
                        return dictionary::DictionaryStore(storage::dictionaries_root())
                            .import_zip(archive->toStdString());
                    },
                    [this, &model, fail, remaining = std::move(remaining),
                     imported =
                         std::move(imported)](const dictionary::ImportOutcome& result) mutable {
                        if (!result.ok) {
                            fail(QString::fromStdString(result.error));
                            return;
                        }
                        if (!result.directory.empty()) {
                            imported.insert(result.directory.filename().string());
                        }
                        downloadNext(model, std::move(remaining), std::move(imported));
                    });
            });
    };
    if (entry.index_url && !entry.index_url->empty()) {
        network.get(url_from(*entry.index_url),
                    [fail, download = std::move(download)](const QByteArray& bytes,
                                                           const QString& error) mutable {
                        if (!error.isEmpty()) {
                            fail(error);
                        } else if (const auto index = dictionary::decode_dictionary_index(bytes)) {
                            download(url_from(index->download_url),
                                     QString::fromStdString(index->title));
                        } else {
                            fail(tr("Could not read dictionary index"));
                        }
                    });
    } else {
        download(url_from(entry.download_url.value_or("")), name);
    }
}

void DictionarySettingsViewModel::checkForUpdates() {
    if (state_->operation != State::Operation::idle || state_->catalog.updatable.empty()) {
        return;
    }
    auto remaining = state_->catalog.updatable;
    std::ranges::reverse(remaining);
    state_->start(*this, State::Operation::checking);
    state_->checkNext(*this, std::move(remaining), {}, {});
}

void DictionarySettingsViewModel::State::checkNext(DictionarySettingsViewModel& model,
                                                   std::vector<Update> remaining,
                                                   std::vector<Update> found, QStringList failed) {
    if (remaining.empty()) {
        candidates = std::move(found);
        emit model.updateCandidatesChanged();
        finish(model, failed.join('\n'));
        emit model.updateCheckFinished();
        return;
    }
    auto entry = std::move(remaining.back());
    remaining.pop_back();
    statusText(model, tr("Checking %1").arg(title_of(entry)));
    const auto url = url_from(entry.index.index_url);
    network.get(
        url,
        [this, &model, entry = std::move(entry), remaining = std::move(remaining),
         found = std::move(found),
         failed = std::move(failed)](const QByteArray& bytes, const QString& error) mutable {
            if (!error.isEmpty()) {
                failed.append(title_of(entry) + QStringLiteral(": ") + error);
            } else if (const auto remote = dictionary::decode_dictionary_index(bytes)) {
                if (dictionary::should_offer_update(entry.index.revision, remote->revision)) {
                    found.push_back(std::move(entry));
                }
            } else {
                failed.append(tr("%1: Could not read dictionary index").arg(title_of(entry)));
            }
            checkNext(model, std::move(remaining), std::move(found), std::move(failed));
        });
}

void DictionarySettingsViewModel::updateDictionaries(const QVariantList& selected) {
    if (state_->operation != State::Operation::idle) {
        return;
    }
    std::vector<State::Update> remaining;
    for (const auto& entry : state_->candidates) {
        if (std::ranges::any_of(selected,
                                [&](const auto& value) { return same_candidate(entry, value); })) {
            remaining.push_back(entry);
        }
    }
    if (!remaining.empty()) {
        state_->selected_updates = remaining;
        std::ranges::reverse(remaining);
        state_->start(*this, State::Operation::updating);
        state_->updateNext(*this, std::move(remaining), {}, false);
    }
}

void DictionarySettingsViewModel::State::updateNext(DictionarySettingsViewModel& model,
                                                    std::vector<Update> remaining,
                                                    QStringList failed, bool any_successful) {
    if (remaining.empty()) {
        std::erase_if(candidates, [this](const auto& candidate) {
            return std::ranges::any_of(selected_updates, [&candidate](const auto& entry) {
                return entry.type == candidate.type && entry.info.path == candidate.info.path;
            });
        });
        selected_updates.clear();
        if (any_successful) {
            settings::GlobalSettings::at_data_root().save_last_dictionary_update(
                QDateTime::currentSecsSinceEpoch());
        }
        reload();
        emit model.rowsChanged();
        finish(model, failed.join('\n'));
        emit model.updateCandidatesChanged();
        emit model.dictionaryUpdateFinished();
        return;
    }
    auto entry = std::move(remaining.back());
    remaining.pop_back();
    statusText(model, tr("Checking %1").arg(title_of(entry)));
    const auto url = url_from(entry.index.index_url);
    network.get(
        url,
        [this, &model, entry = std::move(entry), remaining = std::move(remaining),
         failed = std::move(failed),
         any_successful](const QByteArray& bytes, const QString& error) mutable {
            const auto remote =
                error.isEmpty() ? dictionary::decode_dictionary_index(bytes) : std::nullopt;
            if (!remote) {
                failed.append(title_of(entry) + QStringLiteral(": ") +
                              (error.isEmpty() ? tr("Could not read dictionary index") : error));
                updateNext(model, std::move(remaining), std::move(failed), any_successful);
            } else if (!dictionary::should_offer_update(entry.index.revision, remote->revision)) {
                updateNext(model, std::move(remaining), std::move(failed), true);
            } else {
                const auto title = QString::fromStdString(remote->title);
                statusText(model, tr("Downloading %1").arg(title));
                network.download(
                    url_from(remote->download_url),
                    [this, &model, title, entry = std::move(entry),
                     remaining = std::move(remaining), failed = std::move(failed),
                     any_successful](dictionary::DictionaryDownload::Archive archive,
                                     const QString& error) mutable {
                        const auto installed_title = title_of(entry);
                        auto finish_one = [this, &model, installed_title,
                                           remaining = std::move(remaining),
                                           failed = std::move(failed),
                                           any_successful](const QString& failure) mutable {
                            if (!failure.isEmpty()) {
                                failed.append(installed_title + QStringLiteral(": ") + failure);
                            }
                            updateNext(model, std::move(remaining), std::move(failed),
                                       any_successful || failure.isEmpty());
                        };
                        if (!error.isEmpty()) {
                            finish_one(error);
                            return;
                        }
                        statusText(model, tr("Importing %1").arg(title));
                        // Only the archive install and rename preparation run off the GUI
                        // thread; settings notifications are delivered on the model thread.
                        auto work = [archive = std::move(archive), entry] {
                            return dictionary::DictionaryStore(storage::dictionaries_root())
                                .replace_zip(archive->toStdString(), entry.type, entry.info.title);
                        };
                        run_import(&model, std::move(work),
                                   [entry = std::move(entry), finish_one = std::move(finish_one)](
                                       const dictionary::ImportOutcome& result) mutable {
                                       finish_one(install_update(entry, result));
                                   });
                    });
            }
        });
}

}  // namespace niratan::viewmodels
