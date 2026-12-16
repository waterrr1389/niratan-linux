// SPDX-License-Identifier: GPL-3.0-or-later
//
// Field readers shared by the decoders of stored JSON documents. They follow
// Swift's synthesized Decodable as used by Models/Book.swift,
// Models/Highlight.swift, Models/Sasayaki.swift, Models/Profile.swift,
// Features/Video/VideoMiningHistoryStore.swift and the AnkiConnect note queue.
//
// Two families with different contracts:
//
// Pointer targets (required_*, optional_*, integer_value):
// - required_string: a string only; a missing key, null or any other type
//   returns false and leaves `out` untouched.
// - required_number: any JSON number (isDouble), fractional or not; anything
//   else returns false and leaves `out` untouched.
// - integer_value: an integer property decodes only from a number without a
//   fractional part that fits the property's range, [-2^31, 2^31); anything
//   else, NaN and infinity included, fails instead of saturating.
// - required_integer: integer_value of the key; on failure returns false and
//   leaves `out` untouched.
// - optional_string, optional_number, optional_integer: synthesized Codable
//   decodes an optional property from an absent key and from a null alike,
//   and rejects a value of any other type. They return false only for the
//   last case (leaving `out` untouched), and reset `out` for the first, so an
//   absent key and a null both leave the property empty, following
//   decodeIfPresent.
//   optional_integer accepts what integer_value accepts.
//
// Reference targets, used by the profile settings decoders:
// - read_bool: isBool only; otherwise false and `target` untouched.
// - read_int: any JSON number, stored as QJsonValue::toInt(), which gives 0
//   for a fractional or out-of-int value and still returns true; anything
//   else returns false and leaves `target` untouched.
// - read_optional_string, read_optional_bool, read_optional_int: an absent
//   key or null returns true and leaves `target` untouched (it is not reset);
//   a value of the wrong type returns false; otherwise as the required form.
//
// text converts UTF-8 bytes to a QString; invalid sequences become
// replacement characters as in QString::fromUtf8. to_utf8 is its inverse:
// QString to UTF-8 bytes, with lone surrogates replaced as QString::toUtf8 does.

#pragma once

#include <QJsonObject>
#include <QJsonValue>
#include <QLatin1StringView>
#include <QString>

#include <optional>
#include <string>
#include <string_view>

namespace niratan::json {

QString text(std::string_view value);
std::string to_utf8(const QString& text);

bool required_string(const QJsonObject& object, QLatin1StringView key, std::string* out);
bool required_number(const QJsonObject& object, QLatin1StringView key, double* out);
bool optional_string(const QJsonObject& object, QLatin1StringView key,
                     std::optional<std::string>* out);
bool optional_number(const QJsonObject& object, QLatin1StringView key, std::optional<double>* out);
std::optional<int> integer_value(const QJsonValue& value);
bool required_integer(const QJsonObject& object, QLatin1StringView key, int* out);
bool optional_integer(const QJsonObject& object, QLatin1StringView key, std::optional<int>* out);

bool read_bool(const QJsonObject& object, QLatin1StringView key, bool& target);
bool read_int(const QJsonObject& object, QLatin1StringView key, int& target);
bool read_optional_string(const QJsonObject& object, QLatin1StringView key,
                          std::optional<std::string>& target);
bool read_optional_bool(const QJsonObject& object, QLatin1StringView key,
                        std::optional<bool>& target);
bool read_optional_int(const QJsonObject& object, QLatin1StringView key,
                       std::optional<int>& target);

}  // namespace niratan::json
