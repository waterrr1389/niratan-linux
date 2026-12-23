// SPDX-License-Identifier: GPL-3.0-or-later

#include "site_store.h"

#include <utility>

#include "services/storage/json_file.h"

namespace niratan::remote {
namespace {

std::filesystem::path file_in(const std::filesystem::path& data_root, const std::string& name) {
    return data_root.empty() ? data_root : data_root / name;
}

}  // namespace

SiteStore::SiteStore(std::filesystem::path data_root, const std::string& name)
    : data_root_(std::move(data_root)), titles_file_(file_in(data_root_, name + "_titles.json")),
      key_file_(file_in(data_root_, name + ".json")) {}

QJsonObject SiteStore::choice(const QString& title) const {
    if (titles_file_.empty() || title.isEmpty()) {
        return {};
    }
    return storage::read_json_file(titles_file_).document.object().value(title).toObject();
}

void SiteStore::set_choice(const QString& title, const QJsonObject& choice) {
    if (titles_file_.empty() || title.isEmpty()) {
        return;
    }
    auto titles = storage::read_json_file(titles_file_).document.object();
    titles.insert(title, choice);
    storage::write_json_file(titles_file_, QJsonDocument(titles));
}

}  // namespace niratan::remote
