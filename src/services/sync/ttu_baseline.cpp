// SPDX-License-Identifier: GPL-3.0-or-later

#include "ttu_baseline.h"

#include "services/storage/json_file.h"

#include <QJsonObject>
#include <QJsonValue>

namespace niratan::sync {
namespace {

constexpr auto local_key = "localModified";
constexpr auto remote_key = "remoteModified";

// A JSON number that holds an integer exactly; anything else is no value.
std::optional<std::int64_t> integer(const QJsonValue& value) {
    if (!value.isDouble()) {
        return std::nullopt;
    }
    const auto number = value.toInteger();
    return value.toDouble() == static_cast<double>(number) ? std::optional{number} : std::nullopt;
}

}  // namespace

std::optional<TtuBaseline> load_ttu_baseline(const books::BookStorage& storage,
                                             std::string_view folder) {
    const auto directory = storage.book_directory(folder);
    if (!directory) {
        return std::nullopt;
    }
    const auto read = storage::read_json_file(*directory / ttu_baseline_file);
    if (read.status != storage::JsonReadStatus::success || !read.document.isObject()) {
        return std::nullopt;
    }
    const auto object = read.document.object();
    const auto local = integer(object.value(QLatin1StringView(local_key)));
    const auto remote = integer(object.value(QLatin1StringView(remote_key)));
    if (!local || !remote) {
        return std::nullopt;
    }
    return TtuBaseline{*local, *remote};
}

bool save_ttu_baseline(const books::BookStorage& storage, std::string_view folder,
                       const TtuBaseline& baseline) {
    const auto directory = storage.book_directory(folder);
    if (!directory || !storage.has_book_directory(folder)) {
        return false;
    }
    const auto path = *directory / ttu_baseline_file;
    // write_json_file keeps a damaged file in place; this file is derived state
    // that reads as absent when damaged, so it is replaced instead.
    if (storage::read_json_file(path).status == storage::JsonReadStatus::invalid) {
        std::error_code error;
        std::filesystem::remove(path, error);
    }
    const QJsonObject object{{QLatin1StringView(local_key), qint64{baseline.local_ms}},
                             {QLatin1StringView(remote_key), qint64{baseline.remote_ms}}};
    return storage::write_json_file(path, QJsonDocument(object));
}

}  // namespace niratan::sync
