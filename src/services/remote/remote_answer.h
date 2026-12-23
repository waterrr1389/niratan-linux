// SPDX-License-Identifier: GPL-3.0-or-later
//
// What a request to a site's web API ends in, for the clients that ask one with
// the user's API key.

#pragma once

#include <QString>
#include <QUrl>
#include <QUrlQuery>

#include <initializer_list>
#include <optional>
#include <utility>

namespace niratan::remote {

enum class Failure {
    none,
    // The key is missing, wrong or was replaced.
    unauthorized,
    // Too many requests for now.
    rate_limited,
    // All that the account is allowed in a day; asking again soon is no use.
    quota_used_up,
    // The site wants a paid plan for this.
    needs_payment,
    // What was asked for is not there, or no longer.
    not_found,
    // More bytes than the client takes.
    too_large,
    unreachable,
    // A reply this version does not understand.
    unexpected,
};

template <typename Value> struct Answer {
    std::optional<Value> value;
    Failure failure = Failure::none;
};

inline QUrlQuery query_of(std::initializer_list<std::pair<const char*, QString>> items) {
    QUrlQuery query;
    for (const auto& [name, value] : items) {
        // QUrlQuery keeps "+", which a site would read as a space.
        query.addQueryItem(QLatin1StringView(name),
                           QString::fromLatin1(QUrl::toPercentEncoding(value)));
    }
    return query;
}

}  // namespace niratan::remote
