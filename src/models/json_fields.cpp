// SPDX-License-Identifier: GPL-3.0-or-later

#include "json_fields.h"

#include <QJsonObject>
#include <QJsonValue>
#include <QLatin1StringView>
#include <QString>

#include <cmath>
#include <optional>
#include <string>
#include <string_view>

namespace niratan::json {

QString text(std::string_view value) {
    return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
}

std::string to_utf8(const QString& text) {
    return text.toUtf8().toStdString();
}

bool required_string(const QJsonObject& object, QLatin1StringView key, std::string* out) {
    const QJsonValue value = object.value(key);
    if (!value.isString()) {
        return false;
    }
    *out = value.toString().toStdString();
    return true;
}

bool required_number(const QJsonObject& object, QLatin1StringView key, double* out) {
    const QJsonValue value = object.value(key);
    if (!value.isDouble()) {
        return false;
    }
    *out = value.toDouble();
    return true;
}

bool optional_string(const QJsonObject& object, QLatin1StringView key,
                     std::optional<std::string>* out) {
    const QJsonValue value = object.value(key);
    if (value.isUndefined() || value.isNull()) {
        out->reset();
        return true;
    }
    if (!value.isString()) {
        return false;
    }
    *out = value.toString().toStdString();
    return true;
}

bool optional_number(const QJsonObject& object, QLatin1StringView key, std::optional<double>* out) {
    const QJsonValue value = object.value(key);
    if (value.isUndefined() || value.isNull()) {
        out->reset();
        return true;
    }
    if (!value.isDouble()) {
        return false;
    }
    *out = value.toDouble();
    return true;
}

std::optional<int> integer_value(const QJsonValue& value) {
    if (!value.isDouble()) {
        return std::nullopt;
    }
    const double number = value.toDouble();
    constexpr double kUpperBound = 2147483648.0;  // 2^31, one past INT_MAX
    if (!std::isfinite(number) || std::trunc(number) != number || number < -kUpperBound ||
        number >= kUpperBound) {
        return std::nullopt;
    }
    return static_cast<int>(number);
}

bool required_integer(const QJsonObject& object, QLatin1StringView key, int* out) {
    const std::optional<int> number = integer_value(object.value(key));
    if (!number) {
        return false;
    }
    *out = *number;
    return true;
}

bool optional_integer(const QJsonObject& object, QLatin1StringView key, std::optional<int>* out) {
    const QJsonValue value = object.value(key);
    if (value.isUndefined() || value.isNull()) {
        out->reset();
        return true;
    }
    const std::optional<int> number = integer_value(value);
    if (!number) {
        return false;
    }
    *out = number;
    return true;
}

bool read_bool(const QJsonObject& object, QLatin1StringView key, bool& target) {
    const QJsonValue value = object.value(key);
    if (!value.isBool()) {
        return false;
    }
    target = value.toBool();
    return true;
}

bool read_int(const QJsonObject& object, QLatin1StringView key, int& target) {
    const QJsonValue value = object.value(key);
    if (!value.isDouble()) {
        return false;
    }
    target = value.toInt();
    return true;
}

bool read_optional_string(const QJsonObject& object, QLatin1StringView key,
                          std::optional<std::string>& target) {
    const QJsonValue value = object.value(key);
    if (value.isUndefined() || value.isNull()) {
        return true;
    }
    if (!value.isString()) {
        return false;
    }
    target = value.toString().toStdString();
    return true;
}

bool read_optional_bool(const QJsonObject& object, QLatin1StringView key,
                        std::optional<bool>& target) {
    const QJsonValue value = object.value(key);
    if (value.isUndefined() || value.isNull()) {
        return true;
    }
    if (!value.isBool()) {
        return false;
    }
    target = value.toBool();
    return true;
}

bool read_optional_int(const QJsonObject& object, QLatin1StringView key,
                       std::optional<int>& target) {
    const QJsonValue value = object.value(key);
    if (value.isUndefined() || value.isNull()) {
        return true;
    }
    if (!value.isDouble()) {
        return false;
    }
    target = value.toInt();
    return true;
}

}  // namespace niratan::json
