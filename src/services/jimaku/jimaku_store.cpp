// SPDX-License-Identifier: GPL-3.0-or-later

#include "jimaku_store.h"

#include <QJsonObject>

#include "services/storage/app_roots.h"

namespace niratan::jimaku {

Store Store::at_data_root() {
    return Store(storage::data_root());
}

Store::Store(const std::filesystem::path& data_root) : SiteStore(data_root, "jimaku") {}

std::optional<Remembered> Store::remembered(const QString& title) const {
    const QJsonObject saved = choice(title);
    const Remembered result{saved.value("id").toInt(), saved.value("release").toString()};
    return result.entry > 0 ? std::optional(result) : std::nullopt;
}

void Store::remember(const QString& title, const Remembered& remembered) {
    set_choice(title, {{"id", remembered.entry}, {"release", remembered.release}});
}

}  // namespace niratan::jimaku
