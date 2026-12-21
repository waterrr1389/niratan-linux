// SPDX-License-Identifier: GPL-3.0-or-later

#include "jiten_store.h"

#include <QJsonObject>

#include <system_error>
#include <utility>

#include "services/storage/app_roots.h"
#include "services/storage/json_file.h"

namespace niratan::jiten {

Store Store::at_app_roots() {
    return Store(storage::data_root(), storage::cache_root());
}

Store::Store(std::filesystem::path data_root, std::filesystem::path cache_root)
    : data_root_(std::move(data_root)), cache_root_(std::move(cache_root)) {}

std::filesystem::path Store::key_file() const {
    return data_root_ / "jiten.json";
}

std::filesystem::path Store::titles_file() const {
    return data_root_ / "jiten_titles.json";
}

std::filesystem::path Store::replies() const {
    return cache_root_ / "jiten";
}

QString Store::api_key() const {
    return data_root_.empty()
        ? QString()
        : storage::read_json_file(key_file()).document.object().value("apiKey").toString();
}

bool Store::save_api_key(const QString& key) {
    if (data_root_.empty() ||
        !storage::write_private_json_file(key_file(),
                                          QJsonDocument(QJsonObject{{"apiKey", key}}))) {
        return false;
    }
    drop_replies();
    return true;
}

bool Store::clear_api_key() {
    std::error_code error;
    if (!data_root_.empty()) {
        std::filesystem::remove(key_file(), error);
    }
    drop_replies();
    return !error;
}

void Store::drop_replies() {
    if (!cache_root_.empty()) {
        std::error_code error;
        std::filesystem::remove_all(replies(), error);
    }
}

std::optional<int> Store::remembered_title(const QString& guessed) const {
    if (data_root_.empty()) {
        return std::nullopt;
    }
    const int id = storage::read_json_file(titles_file())
                       .document.object()
                       .value(guessed)
                       .toObject()
                       .value("id")
                       .toInt();
    return id > 0 ? std::optional(id) : std::nullopt;
}

void Store::remember_title(const QString& guessed, int id, const QString& name) {
    if (data_root_.empty() || guessed.isEmpty()) {
        return;
    }
    QJsonObject titles = storage::read_json_file(titles_file()).document.object();
    titles.insert(guessed, QJsonObject{{"id", id}, {"name", name}});
    // Losing the title costs only another search.
    storage::write_json_file(titles_file(), QJsonDocument(titles));
}

std::optional<SavedReply> Store::reply(const QString& name) const {
    if (cache_root_.empty()) {
        return std::nullopt;
    }
    const auto read = storage::read_json_file(replies() / (name.toStdString() + ".json"));
    const QJsonObject object = read.document.object();
    if (!object.value("savedAt").isDouble() || !object.value("reply").isObject()) {
        return std::nullopt;
    }
    return SavedReply{QDateTime::fromSecsSinceEpoch(object.value("savedAt").toInteger()),
                      QJsonDocument(object.value("reply").toObject())};
}

void Store::save_reply(const QString& name, const QJsonDocument& reply) {
    if (!cache_root_.empty()) {
        storage::write_json_file(replies() / (name.toStdString() + ".json"),
                                 QJsonDocument(QJsonObject{
                                     {"savedAt", QDateTime::currentSecsSinceEpoch()},
                                     {"reply", reply.object()},
                                 }));
    }
}

}  // namespace niratan::jiten
