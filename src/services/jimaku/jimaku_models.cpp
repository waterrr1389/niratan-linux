// SPDX-License-Identifier: GPL-3.0-or-later

#include "jimaku_models.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <algorithm>

#include "services/jiten/media_title.h"

namespace niratan::jimaku {
namespace {

// The list's items as `read` understands them; one it does not understand
// spoils the reply.
template <typename Item, typename Read>
std::optional<QList<Item>> parse_list(const QByteArray& reply, Read read) {
    const auto document = QJsonDocument::fromJson(reply);
    if (!document.isArray()) {
        return std::nullopt;
    }
    QList<Item> items;
    for (const auto& value : document.array()) {
        const std::optional<Item> item = read(value.toObject());
        if (!item) {
            return std::nullopt;
        }
        items.append(*item);
    }
    return items;
}

// A title without what its writers differ in: case, width, spaces, punctuation
// and the way a season is written.
QString compared(const QString& title) {
    static const QRegularExpression japanese_season(QStringLiteral("\\s*第?(\\d+)期$"));
    static const QRegularExpression ignored(QStringLiteral(R"([^\p{L}\p{N}]+)"),
                                            QRegularExpression::UseUnicodePropertiesOption);
    QString result =
        jiten::with_plain_season(title.normalized(QString::NormalizationForm_KC).simplified());
    result.replace(japanese_season, QStringLiteral(" \\1"));
    return result.toCaseFolded().remove(ignored);
}

}  // namespace

std::optional<QList<Entry>> parse_entries(const QByteArray& reply) {
    return parse_list<Entry>(reply, [](const QJsonObject& object) -> std::optional<Entry> {
        const auto flags = object.value("flags").toObject();
        Entry entry{
            .id = object.value("id").toInt(),
            .name = object.value("name").toString().trimmed(),
            .english_name = object.value("english_name").toString().trimmed(),
            .japanese_name = object.value("japanese_name").toString().trimmed(),
            .anime = flags.value("anime").toBool(),
            .movie = flags.value("movie").toBool(),
            .unverified = flags.value("unverified").toBool(),
        };
        if (entry.name.isEmpty()) {
            entry.name = entry.english_name.isEmpty() ? entry.japanese_name : entry.english_name;
        }
        return entry.id > 0 && !entry.name.isEmpty() ? std::optional(entry) : std::nullopt;
    });
}

std::optional<QList<RemoteFile>> parse_files(const QByteArray& reply) {
    return parse_list<RemoteFile>(reply, [](const QJsonObject& object) {
        const RemoteFile file{
            .name = object.value("name").toString(),
            .url = object.value("url").toString(),
            .size = object.value("size").toInteger(),
        };
        return file.name.isEmpty() || file.url.isEmpty() ? std::nullopt : std::optional(file);
    });
}

QList<Search> searches_for(const QString& title) {
    static const QRegularExpression season(QStringLiteral(R"(\s+[2-9]$)"));
    static const QRegularExpression film(QStringLiteral(R"(^(劇場版|映画)[\s:：・-]*)"));
    const QString whole = title.simplified();
    QStringList titles;
    for (const QString& variant :
         {whole, QString(whole).remove(film), QString(whole).remove(season)}) {
        if (!variant.isEmpty() && !titles.contains(variant)) {
            titles.append(variant);
        }
    }
    QList<Search> searches;
    for (const auto& variant : titles) {
        for (const bool anime : {true, false}) {
            searches.append({variant, anime});
        }
    }
    return searches;
}

std::optional<qsizetype> entry_named(const QList<Entry>& entries, const QString& title) {
    const QString wanted = compared(title);
    std::optional<qsizetype> found;
    for (qsizetype index = 0; index < entries.size() && !wanted.isEmpty(); ++index) {
        const Entry& entry = entries.at(index);
        const bool named = std::ranges::any_of(
            QStringList{entry.name, entry.english_name, entry.japanese_name},
            [&wanted](const QString& name) { return compared(name) == wanted; });
        if (named && found) {
            return std::nullopt;
        }
        if (named) {
            found = index;
        }
    }
    return found;
}

}  // namespace niratan::jimaku
