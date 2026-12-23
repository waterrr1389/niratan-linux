// SPDX-License-Identifier: GPL-3.0-or-later

#include "key_file.h"

#include <QJsonObject>

#include <system_error>
#include <utility>

#include "services/storage/json_file.h"

namespace niratan::remote {

KeyFile::KeyFile(std::filesystem::path file) : file_(std::move(file)) {}

QString KeyFile::key() const {
    return file_.empty()
        ? QString()
        : storage::read_json_file(file_).document.object().value("apiKey").toString();
}

bool KeyFile::save(const QString& key) {
    return !file_.empty() &&
        storage::write_private_json_file(file_, QJsonDocument(QJsonObject{{"apiKey", key}}));
}

bool KeyFile::clear() {
    std::error_code error;
    if (!file_.empty()) {
        std::filesystem::remove(file_, error);
    }
    return !error;
}

}  // namespace niratan::remote
