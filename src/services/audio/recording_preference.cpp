// SPDX-License-Identifier: GPL-3.0-or-later

#include "services/audio/recording_preference.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

#include <utility>

#include "services/profiles/profile_repository.h"
#include "services/storage/app_roots.h"
#include "services/storage/json_file.h"

namespace niratan::audio {
namespace {

constexpr char kFileName[] = "word_audio.json";
const auto kPreferredRecording = QStringLiteral("preferredRecording");
const auto kSource = QStringLiteral("source");
const auto kKind = QStringLiteral("kind");

// A damaged file, or JSON that is not an object, is left for the owner.
bool writable(const storage::JsonReadResult& read) {
    return read.status == storage::JsonReadStatus::missing ||
        (read.status == storage::JsonReadStatus::success && read.document.isObject());
}

}  // namespace

RecordingPreferenceStore::RecordingPreferenceStore(std::filesystem::path data_root)
    : data_root_(std::move(data_root)) {}

std::optional<RecordingPreferenceStore> RecordingPreferenceStore::at_data_root() {
    auto root = storage::data_root();
    if (root.empty()) {
        return std::nullopt;
    }
    return RecordingPreferenceStore(std::move(root));
}

std::optional<std::filesystem::path> RecordingPreferenceStore::file() const {
    const profiles::ProfileRepository repository(data_root_);
    const auto directory = repository.profile_directory(repository.active_profile().id);
    if (!directory) {
        return std::nullopt;
    }
    return *directory / kFileName;
}

std::optional<dictionary::PreferredRecording> RecordingPreferenceStore::load() const {
    const auto path = file();
    if (!path) {
        return std::nullopt;
    }
    const auto read = storage::read_json_file(*path);
    if (read.status != storage::JsonReadStatus::success) {
        return std::nullopt;
    }
    const QJsonObject value = read.document.object().value(kPreferredRecording).toObject();
    const QString source = value.value(kSource).toString();
    if (source.isEmpty() || !value.value(kKind).isString()) {
        return std::nullopt;
    }
    const QString kind = value.value(kKind).toString().trimmed();
    return dictionary::PreferredRecording{.source = source.toStdString(),
                                          .kind = kind.toStdString()};
}

bool RecordingPreferenceStore::save(const dictionary::PreferredRecording& recording) const {
    const QString kind = QString::fromStdString(recording.kind).trimmed();
    const auto path = file();
    if (recording.source.empty() || !path) {
        return false;
    }
    const auto read = storage::read_json_file(*path);
    if (!writable(read)) {
        return false;
    }
    QJsonObject object = read.document.object();
    object.insert(kPreferredRecording,
                  QJsonObject{{kSource, QString::fromStdString(recording.source)}, {kKind, kind}});
    return storage::write_json_file(*path, QJsonDocument(object));
}

bool RecordingPreferenceStore::forget() const {
    const auto path = file();
    if (!path) {
        return false;
    }
    const auto read = storage::read_json_file(*path);
    if (read.status == storage::JsonReadStatus::missing) {
        return true;
    }
    if (!writable(read)) {
        return false;
    }
    QJsonObject object = read.document.object();
    if (!object.contains(kPreferredRecording)) {
        return true;
    }
    object.remove(kPreferredRecording);
    return storage::write_json_file(*path, QJsonDocument(object));
}

}  // namespace niratan::audio
