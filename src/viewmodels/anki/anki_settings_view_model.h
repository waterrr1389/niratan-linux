// SPDX-License-Identifier: GPL-3.0-or-later
//
// open() loads the active profile and the shared transport and lists, saves
// any changed mappings from template autofill, then pings. Text edits save
// immediately, verbatim except that a whitespace-only field mapping becomes
// empty. A model change uses the same template autofill; for an unknown
// template it preserves mappings, unlike fetch, which always prunes.
// Connect repairs a blank address and saves before pinging. Fetch pings before
// requesting decks, models and each model's fields, in order. Wrong list
// shapes stop silently; wrong field shapes skip that model. Lists and
// selections are replaced together only if there is usable metadata.
//
// A ping (open or Connect) that connects also tells the process-wide offline
// queue (AnkiQueueBackend::anki_connect_answered), which then sends queued
// notes.
//
// When Anki does not answer or refuses, connectionError says so only to a user who asked,
// with Connect or Send Now, also while the page's own check is under way; an
// answer clears it. A failed fetch reports in errorMessage instead. A new
// address or API key ends the connection, as it was found with the old one.
//
// The connection status belongs to the page and has no background retry; the
// profile is not reloaded live while the page is open; the API key is
// persisted; save failures surface as errors.
//
// queuedNotes mirrors the process-wide queue in order, each row {word,
// lastError (in words that help a queued card, "" when absent), added (a QDateTime, from the
// pending note's seconds since 2001-01-01)}, and changes with the queue from any host. sendNow
// pings as Connect does. It and removeQueued are ignored while sending, and removeQueued ignores a
// row out of range. A removed note leaves the queue at once; undoRemoveQueued puts every note
// removed since finishRemoveQueued back.
//
// popupSelectionTextFallback is stored verbatim and saved at once, "" for
// None; popupSelectionTextFallbackOptions is its menu.

#pragma once

#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <memory>

namespace niratan::viewmodels {

class AnkiSettingsViewModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString address READ address WRITE setAddress NOTIFY settingsChanged)
    Q_PROPERTY(QString apiKey READ api_key WRITE setApiKey NOTIFY settingsChanged)
    Q_PROPERTY(QString selectedDeck READ selected_deck WRITE setSelectedDeck NOTIFY settingsChanged)
    Q_PROPERTY(QString selectedNoteType READ selected_note_type WRITE setSelectedNoteType NOTIFY
                   settingsChanged)
    Q_PROPERTY(QStringList availableDecks READ available_decks NOTIFY settingsChanged)
    Q_PROPERTY(QStringList availableNoteTypes READ available_note_types NOTIFY settingsChanged)
    Q_PROPERTY(bool hasSelectedNoteType READ has_selected_note_type NOTIFY settingsChanged)
    Q_PROPERTY(QStringList fields READ fields NOTIFY settingsChanged)
    Q_PROPERTY(QVariantMap fieldMappings READ field_mappings NOTIFY settingsChanged)
    Q_PROPERTY(QStringList mappingOptions READ mapping_options NOTIFY settingsChanged)
    Q_PROPERTY(bool hasFieldDefaults READ has_field_defaults NOTIFY settingsChanged)
    Q_PROPERTY(QString tags READ tags WRITE setTags NOTIFY settingsChanged)
    Q_PROPERTY(
        bool allowDuplicates READ allow_duplicates WRITE setAllowDuplicates NOTIFY settingsChanged)
    Q_PROPERTY(
        QString duplicateScope READ duplicate_scope WRITE setDuplicateScope NOTIFY settingsChanged)
    Q_PROPERTY(
        bool checkAllModels READ check_all_models WRITE setCheckAllModels NOTIFY settingsChanged)
    Q_PROPERTY(
        bool compressImages READ compress_images WRITE setCompressImages NOTIFY settingsChanged)
    Q_PROPERTY(bool compactGlossaries READ compact_glossaries WRITE setCompactGlossaries NOTIFY
                   settingsChanged)
    Q_PROPERTY(QString popupSelectionTextFallback READ popup_selection_text_fallback WRITE
                   setPopupSelectionTextFallback NOTIFY settingsChanged)
    Q_PROPERTY(QStringList popupSelectionTextFallbackOptions READ
                   popup_selection_text_fallback_options CONSTANT)
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    Q_PROPERTY(QString connectionError READ connection_error NOTIFY connectionErrorChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString errorMessage READ error_message NOTIFY errorMessageChanged)
    Q_PROPERTY(int queuedCount READ queued_count NOTIFY queueChanged)
    // The removed notes undoRemoveQueued() would bring back.
    Q_PROPERTY(int removedQueuedCount READ removed_queued_count NOTIFY queueChanged)
    Q_PROPERTY(QVariantList queuedNotes READ queued_notes NOTIFY queueChanged)
    Q_PROPERTY(bool sending READ sending NOTIFY sendingChanged)

   public:
    explicit AnkiSettingsViewModel(QObject* parent = nullptr);
    ~AnkiSettingsViewModel() override;

    QString address() const;
    QString api_key() const;
    QString selected_deck() const;
    QString selected_note_type() const;
    QStringList available_decks() const;
    QStringList available_note_types() const;
    bool has_selected_note_type() const;
    QStringList fields() const;
    QVariantMap field_mappings() const;
    QStringList mapping_options() const;
    bool has_field_defaults() const;
    QString tags() const;
    bool allow_duplicates() const;
    QString duplicate_scope() const;
    bool check_all_models() const;
    bool compress_images() const;
    bool compact_glossaries() const;
    QString popup_selection_text_fallback() const;
    QStringList popup_selection_text_fallback_options() const;
    bool connected() const;
    QString connection_error() const;
    bool busy() const;
    QString error_message() const;
    int queued_count() const;
    int removed_queued_count() const;
    QVariantList queued_notes() const;
    bool sending() const;

    Q_INVOKABLE void open();
    Q_INVOKABLE void close();
    Q_INVOKABLE void connectToAnki();
    Q_INVOKABLE void fetchMetadata();
    Q_INVOKABLE void applyDefaults();
    Q_INVOKABLE void dismissError();
    Q_INVOKABLE void setFieldMapping(const QString& field, const QString& mapping);
    Q_INVOKABLE void removeQueued(int row);
    Q_INVOKABLE void undoRemoveQueued();
    Q_INVOKABLE void finishRemoveQueued();
    Q_INVOKABLE void sendNow();

    void setAddress(const QString& address);
    void setApiKey(const QString& api_key);
    void setSelectedDeck(const QString& deck);
    void setSelectedNoteType(const QString& note_type);
    void setTags(const QString& tags);
    void setAllowDuplicates(bool allow);
    void setDuplicateScope(const QString& scope);
    void setCheckAllModels(bool check);
    void setCompressImages(bool compress);
    void setCompactGlossaries(bool compact);
    void setPopupSelectionTextFallback(const QString& fallback);

   signals:
    void settingsChanged();
    void connectedChanged();
    void connectionErrorChanged();
    void busyChanged();
    void errorMessageChanged();
    void queueChanged();
    void sendingChanged();

   private:
    struct State;
    std::unique_ptr<State> state_;
};

}  // namespace niratan::viewmodels
