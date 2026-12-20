// SPDX-License-Identifier: GPL-3.0-or-later

#include "dictionary_index.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QString>

#include <glaze/json/read.hpp>

#include <charconv>
#include <cmath>
#include <limits>
#include <map>

namespace niratan::dictionary {
namespace {

std::optional<std::int64_t> decode_format(const QJsonValue& format, const QByteArray& bytes) {
    if (!format.isDouble()) {
        return std::nullopt;
    }
    constexpr auto min = std::numeric_limits<std::int64_t>::min();
    constexpr auto max = std::numeric_limits<std::int64_t>::max();
    const auto value = format.toInteger(min);
    if (value != min && value != max) {
        return value;
    }
    // Qt's floating-point fallback can round a number just outside int64
    // to an endpoint. Check the original number at the boundary.
    std::map<std::string, glz::raw_json_view> fields;
    if (glz::read_json(fields, std::string_view(bytes.constData(), bytes.size()))) {
        return std::nullopt;
    }
    const auto token = fields["format"].str;
    std::int64_t exact = 0;
    const auto parsed = std::from_chars(token.data(), token.data() + token.size(), exact);
    if (parsed.ec == std::errc{} && parsed.ptr == token.data() + token.size()) {
        return exact;
    }
    long double decimal = 0;
    const auto wide = std::from_chars(token.data(), token.data() + token.size(), decimal);
    if (wide.ec == std::errc{} && wide.ptr == token.data() + token.size() &&
        decimal >= static_cast<long double>(min) && decimal <= static_cast<long double>(max) &&
        decimal == std::trunc(decimal)) {
        return static_cast<std::int64_t>(decimal);
    }
    return std::nullopt;
}

QString normalized_title(const std::string& title) {
    const auto folded = QString::fromStdString(title)
                            .simplified()
                            .normalized(QString::NormalizationForm_D)
                            .toCaseFolded();
    QString result;
    for (const char32_t scalar : folded.toUcs4()) {
        const auto category = QChar::category(scalar);
        if (category != QChar::Mark_NonSpacing && category != QChar::Mark_SpacingCombining &&
            category != QChar::Mark_Enclosing) {
            result.append(QString::fromUcs4(&scalar, 1));
        }
    }
    return result;
}

}  // namespace

std::optional<DictionaryIndex> decode_dictionary_index(const QByteArray& bytes) {
    const auto document = QJsonDocument::fromJson(bytes);
    if (!document.isObject()) {
        return std::nullopt;
    }
    const auto object = document.object();
    const auto title = object.value("title");
    const auto format = decode_format(object.value("format"), bytes);
    const auto revision = object.value("revision");
    const auto updatable = object.value("isUpdatable");
    const auto index_url = object.value("indexUrl");
    const auto download_url = object.value("downloadUrl");
    if (!title.isString() || !format || !revision.isString() || !updatable.isBool() ||
        !index_url.isString() || !download_url.isString()) {
        return std::nullopt;
    }
    return DictionaryIndex{
        title.toString().toStdString(),     *format,
        revision.toString().toStdString(),  updatable.toBool(),
        index_url.toString().toStdString(), download_url.toString().toStdString()};
}

QByteArray encode_dictionary_index(const DictionaryIndex& index) {
    return QJsonDocument(QJsonObject{{"title", QString::fromStdString(index.title)},
                                     {"format", QJsonValue(static_cast<qint64>(index.format))},
                                     {"revision", QString::fromStdString(index.revision)},
                                     {"isUpdatable", index.is_updatable},
                                     {"indexUrl", QString::fromStdString(index.index_url)},
                                     {"downloadUrl", QString::fromStdString(index.download_url)}})
        .toJson(QJsonDocument::Compact);
}

bool should_offer_update(std::string_view local, std::string_view remote) {
    return local != remote;
}

std::optional<DictionaryIndex>
update_capable_index(const DictionaryIndex& index, DictionaryType type,
                     std::span<const DictionaryRecommendation> recommendations) {
    auto resolved = index;
    resolved.index_url = QString::fromStdString(index.index_url).trimmed().toStdString();
    resolved.is_updatable = true;
    if (!resolved.index_url.empty()) {
        return resolved;
    }
    static const QRegularExpression suffix(QStringLiteral(R"(\s*\[[^\]]+\]\s*$)"));
    const auto title = normalized_title(index.title);
    auto shortened = title;
    shortened.remove(suffix);
    for (const auto& recommendation : recommendations) {
        if (recommendation.type != type || !recommendation.index_url) {
            continue;
        }
        const auto name = normalized_title(recommendation.name);
        if (name == title || name == shortened) {
            resolved.index_url = *recommendation.index_url;
            resolved.download_url = recommendation.download_url.value_or("");
            return resolved;
        }
    }
    return std::nullopt;
}

}  // namespace niratan::dictionary
