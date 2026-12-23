// SPDX-License-Identifier: GPL-3.0-or-later
//
// The source URL identifies a row. Adding trims both fields, refuses duplicate
// URLs and otherwise accepts any text. Local and default entries can be
// toggled or moved, but not deleted.
//
// preferredRecording names the active profile's remembered kind of recording,
// read when the model is created: the kind, or "<source name> (First
// Recording)" for a source's first recording; empty when there is none.

#pragma once

#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

#include <optional>

#include "services/settings/global_settings.h"

namespace niratan::viewmodels {

class WordAudioSettingsViewModel : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QVariantList audioSources READ audioSources NOTIFY audioSourcesChanged)
    Q_PROPERTY(bool enableLocalAudio READ enableLocalAudio NOTIFY enableLocalAudioChanged)
    Q_PROPERTY(bool audioAutoplay READ audioAutoplay NOTIFY audioAutoplayChanged)
    Q_PROPERTY(QString audioPlaybackMode READ audioPlaybackMode NOTIFY audioPlaybackModeChanged)
    Q_PROPERTY(QString audioDatabaseSize READ audioDatabaseSize NOTIFY audioDatabaseSizeChanged)
    Q_PROPERTY(QString preferredRecording READ preferredRecording NOTIFY preferredRecordingChanged)
    // The import of the local database, which runs on without the page.
    Q_PROPERTY(
        bool importingAudioDatabase READ importingAudioDatabase NOTIFY audioDatabaseImportChanged)
    Q_PROPERTY(int audioDatabaseImportPercent READ audioDatabaseImportPercent NOTIFY
                   audioDatabaseImportChanged)
    Q_PROPERTY(QString audioDatabaseError READ audioDatabaseError NOTIFY audioDatabaseImportChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

   public:
    explicit WordAudioSettingsViewModel(QObject* parent = nullptr);

    QVariantList audioSources() const;
    bool enableLocalAudio() const;
    bool audioAutoplay() const;
    QString audioPlaybackMode() const;
    QString audioDatabaseSize() const;
    QString preferredRecording() const;
    bool importingAudioDatabase() const;
    int audioDatabaseImportPercent() const;
    QString audioDatabaseError() const;
    QString error() const;

    Q_INVOKABLE bool addSource(const QString& name, const QString& url);
    Q_INVOKABLE void removeSource(const QString& url);
    Q_INVOKABLE void moveSource(const QString& sourceUrl, const QString& targetUrl);
    Q_INVOKABLE void setSourceEnabled(const QString& url, bool enabled);
    Q_INVOKABLE void setEnableLocalAudio(bool enabled);
    Q_INVOKABLE void setAudioAutoplay(bool enabled);
    Q_INVOKABLE void setAudioPlaybackMode(const QString& mode);
    Q_INVOKABLE void importAudioDatabase(const QUrl& file);
    Q_INVOKABLE void cancelAudioDatabaseImport();
    // Ignored during an import.
    Q_INVOKABLE void deleteAudioDatabase();
    Q_INVOKABLE void refreshDatabaseSize();
    Q_INVOKABLE void forgetPreferredRecording();

   signals:
    void audioSourcesChanged();
    void enableLocalAudioChanged();
    void audioAutoplayChanged();
    void audioPlaybackModeChanged();
    void audioDatabaseSizeChanged();
    void audioDatabaseImportChanged();
    void preferredRecordingChanged();
    void errorChanged();

   private:
    bool saveSources(const std::vector<dictionary::AudioSource>& sources);
    bool report(settings::StoreError result);

    settings::AudioSettings settings_;
    QString database_size_;
    std::optional<dictionary::PreferredRecording> preferred_recording_;
    QString error_;
};

}  // namespace niratan::viewmodels
