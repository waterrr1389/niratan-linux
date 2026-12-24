// SPDX-License-Identifier: GPL-3.0-or-later

#include "services/anki/card_count.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

#include "services/storage/json_file.h"

namespace niratan::anki {
namespace {

std::filesystem::path count_path(const std::filesystem::path& data_root) {
    return data_root / "anki_cards_by_day.json";
}

}  // namespace

int cards_made(const std::filesystem::path& data_root, const QDate& day) {
    return storage::read_json_file(count_path(data_root))
        .document.object()
        .value(day.toString(Qt::ISODate))
        .toInt();
}

bool count_card_made(const std::filesystem::path& data_root, const QDate& day) {
    const auto path = count_path(data_root);
    QJsonObject days = storage::read_json_file(path).document.object();
    const QString key = day.toString(Qt::ISODate);
    days.insert(key, days.value(key).toInt() + 1);
    return storage::write_json_file(path, QJsonDocument(days));
}

}  // namespace niratan::anki
