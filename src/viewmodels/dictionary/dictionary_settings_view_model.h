// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Dictionaries settings page state and commands, following
// Features/Settings/DictionaryView.swift (body, dictionaryTypePicker,
// deleteDictionary, reorderDictionary, DictionaryCategoryPicker,
// RecommendedDictionarySelectionSheet, DictionaryUpdateSelectionSheet,
// DictionaryBehaviorSettingsSections, CollapsedDictionariesSheet) and
// Core/DictionaryManager.swift (loadDictionaries,
// applyActiveProfileDictionaryConfiguration, toggleDictionary,
// setDictionaryCategory, moveDictionary, updateOrder, deleteDictionary,
// importDictionary, importRecommendedDictionaries, enableDictionaries,
// refreshAvailableDictionaryUpdates, updateDictionaries,
// toggleCollapsedDictionary, saveCollapsedDictionaries), with
// Core/ProfileRepository.swift (removeDictionaryReferences),
// Models/Dictionary.swift (DictionaryType, DictionaryCategory,
// DictionaryReorder.destinationOffset, DictionaryIndex,
// DictionaryUpdateSourceResolver) and Core/UserConfig.swift
// (expandFirstDictionary, deduplicatePitchAccents).
//
// This page manages the dictionary library and the lookup behaviour settings.
// It is a pushed page reached from the Settings rail.
//
// Rows are the selected type's resolved list of the active profile, in list
// order, as {"title", "enabled", "category"}; a new page starts on Term and
// the type picker accepts the Swift raw values Term, Frequency, Pitch and
// Kanji. openAsync() performs the initial catalog read on a worker and applies
// it on the GUI thread; refresh() and commands keep their synchronous reload.
// Every command resolves the active profile again, reads its
// dictionary_config.json, scans the typed store and resolves each type; it
// writes the four lists through save_dictionary_config, so the selected list
// changes and the other lists keep their entries and orders.
//
// setEnabled and setCategory change the selected type only; setCategory is a
// no-op for every type but Term because only term entries carry a category.
// move uses DictionaryReorder.destinationOffset (a target after the source
// means insert after it) and renumbers the selected list to 0..n-1; the other
// lists are not renumbered. remove follows deleteDictionary: it removes the
// title from every profile and collapsed set through
// remove_dictionary_references, deletes the selected type's installed
// directory only, drops and renumbers the selected list, then saves. A copy
// under another type stays installed and stays in the active profile's config.
//
// importFiles imports local zips synchronously through DictionaryStore and
// keeps one message for the failures; when at least one file imports, every
// imported title is enabled in all four lists and the config is saved once.
// downloadRecommendations, checkForUpdates and updateDictionaries follow
// DictionaryManager's network flows and run asynchronously; isImporting,
// isUpdating and isCheckingUpdates gate the action buttons, and currentImport
// carries the status line. lastUpdate reads lastDictionaryUpdate from
// settings.json. A dictionary row shows its directory name only: the list
// carries no revision caption. Reordering is a drag on the row handle, and
// the row menu keeps Move Up and Move Down for the keyboard. There is no live
// watcher; refresh() reloads after external edits.
//
// frequencyDictionaryTitles follows DictionaryView.frequencyDictionaryTitles:
// the active profile's resolved Frequency list filtered to enabled entries, in
// list order, as titles only. The Settings page's frequency sort picker offers
// them. Every command and refresh() recompute it from the same context, so
// enabling, disabling, importing and removing update it with rows.

#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include <memory>
#include <vector>

#include "models/dictionary/dictionary_recommendation.h"

namespace niratan::viewmodels {

class DictionarySettingsViewModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString dictionaryType READ dictionary_type NOTIFY rowsChanged)
    Q_PROPERTY(QVariantList rows READ rows NOTIFY rowsChanged)
    Q_PROPERTY(QVariantList recommended READ recommended NOTIFY rowsChanged)
    Q_PROPERTY(
        QStringList frequencyDictionaryTitles READ frequencyDictionaryTitles NOTIFY rowsChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QVariantList updateCandidates READ updateCandidates NOTIFY updateCandidatesChanged)
    Q_PROPERTY(bool hasUpdatableDictionaries READ hasUpdatableDictionaries NOTIFY rowsChanged)
    Q_PROPERTY(bool isImporting READ isImporting NOTIFY operationChanged)
    Q_PROPERTY(bool isUpdating READ isUpdating NOTIFY operationChanged)
    Q_PROPERTY(bool isCheckingUpdates READ isCheckingUpdates NOTIFY operationChanged)
    Q_PROPERTY(QString currentImport READ currentImport NOTIFY operationChanged)
    Q_PROPERTY(QString lastUpdate READ lastUpdate NOTIFY operationChanged)
    Q_PROPERTY(QStringList collapsedTitles READ collapsedTitles NOTIFY rowsChanged)
    Q_PROPERTY(QStringList termDictionaryTitles READ termDictionaryTitles NOTIFY rowsChanged)

   public:
    explicit DictionarySettingsViewModel(QObject* parent = nullptr);
    explicit DictionarySettingsViewModel(
        std::vector<dictionary::DictionaryRecommendation> recommendations,
        QObject* parent = nullptr);
    ~DictionarySettingsViewModel() override;

    QString dictionary_type() const;
    QVariantList rows() const;
    QVariantList recommended() const;
    QStringList frequencyDictionaryTitles() const;
    QString error() const;
    QVariantList updateCandidates() const;
    bool hasUpdatableDictionaries() const;
    bool isImporting() const;
    bool isUpdating() const;
    bool isCheckingUpdates() const;
    QString currentImport() const;
    QString lastUpdate() const;
    QStringList collapsedTitles() const;
    QStringList termDictionaryTitles() const;

    Q_INVOKABLE void openAsync();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void selectType(const QString& type);
    Q_INVOKABLE void importFiles(const QVariantList& urls);
    Q_INVOKABLE void setEnabled(const QString& title, bool enabled);
    Q_INVOKABLE void setCategory(const QString& title, const QString& category);
    Q_INVOKABLE void move(const QString& title, const QString& target_title);
    Q_INVOKABLE void remove(const QString& title);
    Q_INVOKABLE void downloadRecommendations(const QVariantList& ids);
    Q_INVOKABLE void checkForUpdates();
    Q_INVOKABLE void updateDictionaries(const QVariantList& candidates);
    Q_INVOKABLE void toggleCollapsed(const QString& title);

   signals:
    void rowsChanged();
    void errorChanged();
    void operationChanged();
    void updateCandidatesChanged();
    void recommendationDownloadFinished();
    void updateCheckFinished();
    void dictionaryUpdateFinished();

   private:
    struct State;
    std::unique_ptr<State> state_;
};

}  // namespace niratan::viewmodels
