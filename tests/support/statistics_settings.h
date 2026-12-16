// SPDX-License-Identifier: GPL-3.0-or-later
//
// write_statistics_settings writes the data root's settings.json with
// statistics `enabled`, the given autostart mode ("On" or "Off"), a midnight
// reset and the reset time already migrated to minutes, creating the data
// root first. False when the file cannot be opened or nothing is written.

#pragma once

#include <QFile>
#include <QIODevice>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

#include <filesystem>
#include <system_error>

#include "services/storage/app_paths.h"

namespace niratan::test {

inline bool write_statistics_settings(bool enabled, const QString& autostart_mode) {
    const auto root = niratan::storage::data_root();
    std::error_code error;
    std::filesystem::create_directories(root, error);
    const QJsonObject settings{
        {"enableStatistics", enabled},
        {"statisticsAutostartMode", autostart_mode},
        {"statisticsResetTime", 0},
        {"statisticsResetTimeMigratedToMinutes", true},
    };
    QFile file(QString::fromStdString((root / "settings.json").string()));
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
        file.write(QJsonDocument(settings).toJson()) > 0;
}

}  // namespace niratan::test
