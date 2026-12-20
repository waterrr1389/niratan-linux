// SPDX-License-Identifier: GPL-3.0-or-later

#include "services/dictionary/search_history.h"

#include <QByteArray>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QSaveFile>
#include <QString>

#include <algorithm>
#include <optional>
#include <utility>

namespace niratan::dictionary {
namespace {

QString file_name(const std::filesystem::path& path) {
    return QString::fromStdString(path.string());
}

// [SearchHistoryEntry] Decodable: any entry that does not decode fails the
// whole array.
std::optional<std::vector<SearchHistoryEntry>> decode(const QByteArray& bytes) {
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(bytes, &error);
    if (error.error != QJsonParseError::NoError || !document.isArray()) {
        return std::nullopt;
    }
    std::vector<SearchHistoryEntry> entries;
    for (const QJsonValue& value : document.array()) {
        if (!value.isObject()) {
            return std::nullopt;
        }
        const QJsonObject object = value.toObject();
        const QJsonValue term = object.value(QStringLiteral("term"));
        const QJsonValue date = object.value(QStringLiteral("date"));
        if (!term.isString() || !date.isDouble()) {
            return std::nullopt;
        }
        entries.push_back({term.toString().toStdString(), date.toDouble()});
    }
    return entries;
}

std::vector<SearchHistoryEntry> load(const std::filesystem::path& path) {
    QFile file(file_name(path));
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return decode(file.readAll()).value_or(std::vector<SearchHistoryEntry>{});
}

}  // namespace

std::filesystem::path search_history_path(const std::filesystem::path& data_root) {
    return data_root / "search_history.json";
}

SearchHistory::SearchHistory(std::filesystem::path data_root)
    : data_root_(std::move(data_root)), entries_(load(search_history_path(data_root_))) {}

const std::vector<SearchHistoryEntry>& SearchHistory::entries() const {
    return entries_;
}

void SearchHistory::add(std::string term, double date) {
    std::erase_if(entries_,
                  [&term](const SearchHistoryEntry& entry) { return entry.term == term; });
    entries_.insert(entries_.begin(), {std::move(term), date});
    if (entries_.size() > max_search_history) {
        entries_.resize(max_search_history);
    }
    save();
}

void SearchHistory::remove(std::string_view term) {
    std::erase_if(entries_, [term](const SearchHistoryEntry& entry) { return entry.term == term; });
    save();
}

void SearchHistory::clear() {
    entries_.clear();
    save();
}

// BookStorage.save: the whole array, indented, replaced atomically; a failed
// write leaves the previous file, as Swift's try? does.
void SearchHistory::save() const {
    QJsonArray array;
    for (const SearchHistoryEntry& entry : entries_) {
        array.append(QJsonObject{{QStringLiteral("term"), QString::fromStdString(entry.term)},
                                 {QStringLiteral("date"), entry.date}});
    }
    QSaveFile file(file_name(search_history_path(data_root_)));
    if (!file.open(QIODevice::WriteOnly)) {
        return;
    }
    file.write(QJsonDocument(array).toJson(QJsonDocument::Indented));
    file.commit();
}

}  // namespace niratan::dictionary
