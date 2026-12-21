// SPDX-License-Identifier: GPL-3.0-or-later

#include "oauth_credentials.h"

#include "services/storage/json_file.h"

#include <QJsonObject>

#include <utility>

namespace niratan::sync {
namespace {

bool fail(std::string* error, std::string reason) {
    if (error) {
        *error = std::move(reason);
    }
    return false;
}

}  // namespace

CredentialsStore::CredentialsStore(std::filesystem::path file) : file_(std::move(file)) {}

std::optional<GoogleDriveCredentials> CredentialsStore::load(std::string* error) const {
    if (error) {
        error->clear();
    }
    const auto read = storage::read_json_file(file_);
    if (read.status != storage::JsonReadStatus::success) {
        fail(error, read.error);
        return std::nullopt;
    }
    const auto object = read.document.object();
    const auto access = object.value("accessToken");
    const auto refresh = object.value("refreshToken");
    const auto client = object.value("clientId");
    const auto secret = object.value("clientSecret");
    if (!access.isString() || !refresh.isString() || !client.isString() ||
        (!secret.isUndefined() && !secret.isNull() && !secret.isString())) {
        fail(error, "Invalid credentials document");
        return std::nullopt;
    }
    return GoogleDriveCredentials{access.toString().toStdString(), refresh.toString().toStdString(),
                                  client.toString().toStdString(),
                                  secret.isString() ? std::optional{secret.toString().toStdString()}
                                                    : std::nullopt};
}

bool CredentialsStore::save(const GoogleDriveCredentials& credentials, std::string* error) const {
    if (error) {
        error->clear();
    }
    if (file_.empty()) {
        return fail(error, "Credentials path is empty");
    }
    QJsonObject object{{"accessToken", QString::fromStdString(credentials.access_token)},
                       {"refreshToken", QString::fromStdString(credentials.refresh_token)},
                       {"clientId", QString::fromStdString(credentials.client_id)}};
    if (credentials.client_secret) {
        object.insert("clientSecret", QString::fromStdString(*credentials.client_secret));
    }
    return storage::write_private_json_file(file_, QJsonDocument(object), error);
}

bool CredentialsStore::clear() {
    std::error_code error;
    std::filesystem::remove(file_, error);
    return !error;
}

}  // namespace niratan::sync
