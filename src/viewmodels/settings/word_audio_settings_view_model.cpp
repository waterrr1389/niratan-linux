// SPDX-License-Identifier: GPL-3.0-or-later

#include "word_audio_settings_view_model.h"

#include <QVariantMap>

#include <algorithm>
#include <utility>

#include "services/audio/local_audio_database.h"
#include "services/audio/recording_preference.h"
#include "viewmodels/reader/reader_view_model.h"
#include "viewmodels/settings/audio_database_import.h"

namespace niratan::viewmodels {
namespace {

bool is_local_source(const std::string& url) {
    const auto legacy = dictionary::legacy_local_audio_urls();
    return url == dictionary::local_audio_source().url ||
        std::ranges::find(legacy, url) != legacy.end();
}

}  // namespace

WordAudioSettingsViewModel::WordAudioSettingsViewModel(QObject* parent)
    : QObject(parent), settings_(settings::GlobalSettings::at_data_root().audio_settings()) {
    auto& database_import = AudioDatabaseImport::shared();
    if (!database_import.running()) {
        audio::remove_unfinished_audio_imports();
    }
    connect(&database_import, &AudioDatabaseImport::changed, this, [this] {
        refreshDatabaseSize();
        emit audioDatabaseImportChanged();
    });
    refreshDatabaseSize();
    if (const auto store = audio::RecordingPreferenceStore::at_data_root()) {
        preferred_recording_ = store->load();
    }
    // The first-recording label names the source, which a row edit can change.
    connect(this, &WordAudioSettingsViewModel::audioSourcesChanged, this,
            &WordAudioSettingsViewModel::preferredRecordingChanged);
}

QVariantList WordAudioSettingsViewModel::audioSources() const {
    QVariantList rows;
    for (const auto& source : settings_.sources) {
        rows.push_back(QVariantMap{
            {QStringLiteral("name"), QString::fromStdString(source.name)},
            {QStringLiteral("url"), QString::fromStdString(source.url)},
            {QStringLiteral("isEnabled"), source.is_enabled},
            {QStringLiteral("isCustom"), !source.is_default && !is_local_source(source.url)}});
    }
    return rows;
}
bool WordAudioSettingsViewModel::enableLocalAudio() const {
    return settings_.enable_local_audio;
}
bool WordAudioSettingsViewModel::audioAutoplay() const {
    return settings_.autoplay;
}
QString WordAudioSettingsViewModel::audioPlaybackMode() const {
    return QString::fromStdString(settings_.playback_mode);
}
QString WordAudioSettingsViewModel::audioDatabaseSize() const {
    return database_size_;
}
QString WordAudioSettingsViewModel::preferredRecording() const {
    if (!preferred_recording_) {
        return {};
    }
    if (!preferred_recording_->kind.empty()) {
        return QString::fromStdString(preferred_recording_->kind);
    }
    const auto source = std::ranges::find(settings_.sources, preferred_recording_->source,
                                          &dictionary::AudioSource::url);
    const QString name = source == settings_.sources.end()
        ? QString::fromStdString(preferred_recording_->source)
        : source->name == "Default" ? tr("Default")
                                    : QString::fromStdString(source->name);
    return tr("%1 (First Recording)").arg(name);
}
bool WordAudioSettingsViewModel::importingAudioDatabase() const {
    return AudioDatabaseImport::shared().running();
}
int WordAudioSettingsViewModel::audioDatabaseImportPercent() const {
    return AudioDatabaseImport::shared().percent();
}
QString WordAudioSettingsViewModel::audioDatabaseError() const {
    return AudioDatabaseImport::shared().error();
}
QString WordAudioSettingsViewModel::error() const {
    return error_;
}

void WordAudioSettingsViewModel::forgetPreferredRecording() {
    const auto store = audio::RecordingPreferenceStore::at_data_root();
    if (!report(store && store->forget() ? settings::StoreError::none
                                         : settings::StoreError::io_error)) {
        return;
    }
    if (preferred_recording_) {
        preferred_recording_.reset();
        emit preferredRecordingChanged();
    }
}

bool WordAudioSettingsViewModel::report(settings::StoreError result) {
    const bool ok = result == settings::StoreError::none;
    const QString message = ok ? QString{} : tr("Could not save word audio settings.");
    if (error_ != message) {
        error_ = message;
        emit errorChanged();
    }
    return ok;
}

bool WordAudioSettingsViewModel::saveSources(const std::vector<dictionary::AudioSource>& sources) {
    if (!report(settings::GlobalSettings::at_data_root().save_audio_sources(sources))) {
        return false;
    }
    settings_.sources = sources;
    emit audioSourcesChanged();
    return true;
}

bool WordAudioSettingsViewModel::addSource(const QString& name, const QString& url) {
    auto title = name.trimmed().toStdString();
    auto id = url.trimmed().toStdString();
    if (title.empty() || id.empty() ||
        std::ranges::find(settings_.sources, id, &dictionary::AudioSource::url) !=
            settings_.sources.end()) {
        return false;
    }
    auto sources = settings_.sources;
    sources.push_back({std::move(title), std::move(id), true, false});
    return saveSources(sources);
}

void WordAudioSettingsViewModel::removeSource(const QString& url) {
    const auto id = url.toStdString();
    auto sources = settings_.sources;
    if (is_local_source(id) || std::ranges::any_of(sources, [&](const auto& source) {
            return source.url == id && source.is_default;
        })) {
        return;
    }
    if (std::erase_if(sources, [&](const auto& source) { return source.url == id; }) != 0) {
        saveSources(sources);
    }
}

void WordAudioSettingsViewModel::moveSource(const QString& sourceUrl, const QString& targetUrl) {
    auto sources = settings_.sources;
    const auto source =
        std::ranges::find(sources, sourceUrl.toStdString(), &dictionary::AudioSource::url);
    const auto target =
        std::ranges::find(sources, targetUrl.toStdString(), &dictionary::AudioSource::url);
    if (source == sources.end() || target == sources.end()) {
        return;
    }
    const int index = static_cast<int>(source - sources.begin());
    const auto destination =
        dictionary::destination_offset(index, static_cast<int>(target - sources.begin()));
    if (destination) {
        if (*destination > index) {
            std::rotate(source, source + 1, sources.begin() + *destination);
        } else {
            std::rotate(sources.begin() + *destination, source, source + 1);
        }
        saveSources(sources);
    }
}

void WordAudioSettingsViewModel::setSourceEnabled(const QString& url, bool enabled) {
    auto sources = settings_.sources;
    const auto source =
        std::ranges::find(sources, url.toStdString(), &dictionary::AudioSource::url);
    if (source != sources.end() && source->is_enabled != enabled) {
        source->is_enabled = enabled;
        saveSources(sources);
    }
}

void WordAudioSettingsViewModel::setEnableLocalAudio(bool enabled) {
    auto store = settings::GlobalSettings::at_data_root();
    if (enabled == settings_.enable_local_audio ||
        !report(store.save_enable_local_audio(enabled))) {
        return;
    }
    settings_ = store.audio_settings();
    ReaderViewModel::instance()->setLocalAudioEnabled(enabled);
    emit audioSourcesChanged();
    emit enableLocalAudioChanged();
}

void WordAudioSettingsViewModel::setAudioAutoplay(bool enabled) {
    if (enabled != settings_.autoplay &&
        report(settings::GlobalSettings::at_data_root().save_audio_autoplay(enabled))) {
        settings_.autoplay = enabled;
        emit audioAutoplayChanged();
    }
}

void WordAudioSettingsViewModel::setAudioPlaybackMode(const QString& mode) {
    const auto id = mode.toStdString();
    if (id != settings_.playback_mode &&
        report(settings::GlobalSettings::at_data_root().save_audio_playback_mode(id))) {
        settings_.playback_mode = id;
        emit audioPlaybackModeChanged();
    }
}

void WordAudioSettingsViewModel::importAudioDatabase(const QUrl& file) {
    AudioDatabaseImport::shared().start(file);
}

void WordAudioSettingsViewModel::cancelAudioDatabaseImport() {
    AudioDatabaseImport::shared().cancel();
}

void WordAudioSettingsViewModel::deleteAudioDatabase() {
    if (importingAudioDatabase()) {
        return;
    }
    // The size is cleared even when the delete fails.
    audio::delete_local_audio_database();
    if (!database_size_.isEmpty()) {
        database_size_.clear();
        emit audioDatabaseSizeChanged();
    }
}

void WordAudioSettingsViewModel::refreshDatabaseSize() {
    const auto size = audio::local_audio_database_size();
    if (database_size_ != size) {
        database_size_ = size;
        emit audioDatabaseSizeChanged();
    }
}

}  // namespace niratan::viewmodels
