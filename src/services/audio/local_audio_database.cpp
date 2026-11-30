// SPDX-License-Identifier: GPL-3.0-or-later

#include "local_audio_database.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QString>
#include <QUrl>

#include "services/audio/local_audio.h"
#include "services/storage/app_roots.h"

namespace niratan::audio {

std::string local_audio_database_path() {
    const auto root = storage::data_root();
    return root.empty() ? std::string{} : (root / kLocalAudioPath).string();
}

QString local_audio_database_size() {
    const QFileInfo file(QString::fromStdString(local_audio_database_path()));
    return file.isFile() ? QLocale().formattedDataSize(file.size(), 2, QLocale::DataSizeSIFormat)
                         : QString{};
}

bool import_local_audio_database(const QUrl& file) {
    const auto target = QString::fromStdString(local_audio_database_path());
    if (!file.isLocalFile() || target.isEmpty() ||
        !QDir().mkpath(QFileInfo(target).absolutePath()) || !delete_local_audio_database()) {
        return false;
    }
    return QFile::copy(file.toLocalFile(), target);
}

bool delete_local_audio_database() {
    const auto path = QString::fromStdString(local_audio_database_path());
    return path.isEmpty() || !QFile::exists(path) || QFile::remove(path);
}

}  // namespace niratan::audio
