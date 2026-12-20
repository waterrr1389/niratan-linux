// SPDX-License-Identifier: GPL-3.0-or-later
//
// Whole-file reads and writes shared by the tests. None creates a missing
// parent directory.
//
// - write_bytes / write_file: replace the file with `bytes` (QFile's WriteOnly
//   truncates); false when it cannot be opened or not every byte is written.
//   write_bytes takes a std::filesystem::path, write_file a QString.
// - read_bytes / read_file: the file's bytes, empty when it cannot be opened.
// - write_text: replace the file with `text` through std::ofstream; failures
//   are not reported.
// - read_text: the file's bytes as a std::string, empty when it cannot be
//   opened.
// - read_object: the file parsed as a JSON object, empty when it is missing,
//   not JSON or not an object.

#pragma once

#include <QByteArray>
#include <QFile>
#include <QIODevice>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace niratan::test {

inline bool write_bytes(const std::filesystem::path& path, const QByteArray& bytes) {
    QFile file(QString::fromStdString(path.string()));
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
        file.write(bytes) == bytes.size();
}

inline QByteArray read_bytes(const std::filesystem::path& path) {
    QFile file(QString::fromStdString(path.string()));
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return file.readAll();
}

inline bool write_file(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
        file.write(bytes) == bytes.size();
}

inline QByteArray read_file(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

inline void write_text(const std::filesystem::path& path, const std::string& text) {
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    stream << text;
}

inline std::string read_text(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
}

inline QJsonObject read_object(const std::filesystem::path& path) {
    return QJsonDocument::fromJson(QByteArray::fromStdString(read_text(path))).object();
}

}  // namespace niratan::test
