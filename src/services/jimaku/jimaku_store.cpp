// SPDX-License-Identifier: GPL-3.0-or-later

#include "jimaku_store.h"

#include <QJsonObject>

#include "services/storage/app_roots.h"
#include "services/storage/json_file.h"

namespace niratan::jimaku {

Store Store::at_data_root() {
    return Store(storage::data_root());
}

Store::Store(const std::filesystem::path& data_root)
    : data_root_(data_root), key_file_(data_root.empty() ? data_root : data_root / "jimaku.json") {}

std::filesystem::path Store::titles_file() const {
    return data_root_ / "jimaku_titles.json";
}

std::optional<Remembered> Store::remembered(const QString& title) const {
    if (data_root_.empty() || title.isEmpty()) {
        return std::nullopt;
    }
    const auto titles = storage::read_json_file(titles_file()).document.object();
    const auto saved = titles.value(title).toObject();
    const Remembered result{saved.value("id").toInt(), saved.value("release").toString()};
    return result.entry > 0 ? std::optional(result) : std::nullopt;
}

void Store::remember(const QString& title, const Remembered& remembered) {
    if (data_root_.empty() || title.isEmpty()) {
        return;
    }
    auto titles = storage::read_json_file(titles_file()).document.object();
    titles.insert(title, QJsonObject{{"id", remembered.entry}, {"release", remembered.release}});
    // Losing the choice costs only making it again.
    storage::write_json_file(titles_file(), QJsonDocument(titles));
}

}  // namespace niratan::jimaku
