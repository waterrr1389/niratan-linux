// SPDX-License-Identifier: GPL-3.0-or-later
//
// JSON sidecar handling follows Niratan-win's NiratanJsonFileStore.
//
// read_json_file separates a missing file from a damaged one: a file that
// cannot be read or parsed is invalid and carries the reason, so a caller can
// keep the original bytes and warn instead of treating the file as empty.
// Nothing is normalized on read.
//
// write_json_file writes indented JSON through QSaveFile, so a half written
// sidecar is never visible at the target path. It refuses to replace an
// existing file that is not valid JSON; the caller must fix or remove the file
// explicitly. Parent directories are created.
//
// write_private_json_file is for credentials: the file is readable by the owner
// only from its first byte, and it replaces a damaged one.

#pragma once

#include <QJsonDocument>

#include <filesystem>
#include <string>

namespace niratan::storage {

enum class JsonReadStatus { missing, success, invalid };

struct JsonReadResult {
    JsonReadStatus status = JsonReadStatus::missing;
    QJsonDocument document;
    // Empty unless status is invalid.
    std::string error;
};

JsonReadResult read_json_file(const std::filesystem::path& path);

// False on any failure, including a damaged target and an unwritable path.
// error, when given, receives a reason. The target is left unchanged.
bool write_json_file(const std::filesystem::path& path, const QJsonDocument& document,
                     std::string* error = nullptr);

bool write_private_json_file(const std::filesystem::path& path, const QJsonDocument& document,
                             std::string* error = nullptr);

}  // namespace niratan::storage
