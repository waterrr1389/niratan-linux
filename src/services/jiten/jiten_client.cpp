// SPDX-License-Identifier: GPL-3.0-or-later

#include "jiten_client.h"

#include <QNetworkReply>
#include <QNetworkRequest>

#include <chrono>
#include <utility>

namespace niratan::jiten {
namespace {

constexpr auto kTimeout = std::chrono::seconds(20);

QString series_name(int id) {
    return QStringLiteral("series-%1").arg(id);
}

// The number is raised whenever the request asks for other words or a saved
// reply lacks something parse_words() needs, so that no list picked by earlier
// rules is shown.
QString words_name(int deck_id) {
    return QStringLiteral("words-2-%1").arg(deck_id);
}

QUrlQuery query_of(std::initializer_list<std::pair<const char*, QString>> items) {
    QUrlQuery query;
    for (const auto& [name, value] : items) {
        // QUrlQuery keeps "+", which the site would read as a space.
        query.addQueryItem(QLatin1StringView(name),
                           QString::fromLatin1(QUrl::toPercentEncoding(value)));
    }
    return query;
}

Failure failure_of(const QNetworkReply& reply) {
    const int status = reply.attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 401 || status == 403) {
        return Failure::unauthorized;
    }
    if (status == 429) {
        return Failure::rate_limited;
    }
    return reply.error() == QNetworkReply::NoError ? Failure::none : Failure::unreachable;
}

template <typename Value>
Answer<Value> parsed(Failure failure, const QJsonDocument& reply,
                     std::optional<Value> (*parse)(const QJsonDocument&)) {
    if (failure != Failure::none) {
        return {.value = std::nullopt, .failure = failure};
    }
    auto value = parse(reply);
    const Failure result = value ? Failure::none : Failure::unexpected;
    return {.value = std::move(value), .failure = result};
}

}  // namespace

QString Client::default_url() {
    return QStringLiteral("https://api.jiten.moe/api");
}

QString Client::page_url(int id) {
    return QStringLiteral("https://jiten.moe/decks/media/%1/detail").arg(id);
}

Client::Client(QString base_url, Store store, QObject* parent)
    : QObject(parent), base_url_(std::move(base_url)), store_(std::move(store)), network_(this) {}

void Client::get(const QString& path, const QUrlQuery& query, const QString& api_key, Reply reply) {
    QUrl url(base_url_ + u'/' + path);
    url.setQuery(query);
    QNetworkRequest request(url);
    request.setTransferTimeout(kTimeout);
    // The key must not follow a redirect to another host.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::SameOriginRedirectPolicy);
    if (!api_key.isEmpty()) {
        request.setRawHeader("X-Api-Key", api_key.toUtf8());
    }
    QNetworkReply* network_reply = network_.get(request);
    connect(
        network_reply, &QNetworkReply::finished, this, [network_reply, reply = std::move(reply)] {
            network_reply->deleteLater();
            reply(failure_of(*network_reply), QJsonDocument::fromJson(network_reply->readAll()));
        });
}

template <typename Value>
std::optional<Saved<Value>> Client::saved(const QString& name, Parser<Value> parse) const {
    const auto saved = store_.reply(name);
    auto value = saved ? parse(saved->reply) : std::nullopt;
    if (!value) {
        return std::nullopt;
    }
    return Saved<Value>{.value = std::move(*value), .saved_at = saved->saved_at};
}

template <typename Value>
void Client::finish(const QString& name, const QString& key, Failure failure,
                    const QJsonDocument& reply, Parser<Value> parse,
                    const Callback<Value>& callback) {
    auto answer = parsed(failure, reply, parse);
    // The figures belong to the account that asked, which may have been
    // disconnected or replaced meanwhile.
    if (answer.value && store_.api_key() == key) {
        store_.save_reply(name, trimmed(reply));
    }
    callback(std::move(answer));
}

std::optional<Saved<Series>> Client::saved_series(int id) const {
    return saved<Series>(series_name(id), &parse_series);
}

std::optional<Saved<QList<Word>>> Client::saved_unknown_words(int deck_id) const {
    return saved<QList<Word>>(words_name(deck_id), &parse_words);
}

void Client::known_words(const QString& api_key, Callback<int> callback) {
    get(QStringLiteral("user/vocabulary/known-ids/amount"), {}, api_key,
        [callback = std::move(callback)](Failure failure, const QJsonDocument& reply) {
            callback(parsed(failure, reply, &parse_known_words));
        });
}

void Client::search(const QString& title, Callback<QList<Title>> callback) {
    get(QStringLiteral("media-deck/search-suggestions"),
        query_of({{"query", title}, {"limit", QStringLiteral("10")}}), store_.api_key(),
        [callback = std::move(callback)](Failure failure, const QJsonDocument& reply) {
            callback(parsed(failure, reply, &parse_titles));
        });
}

void Client::search_books(const QString& title, Callback<QList<Title>> callback) {
    // The search over every kind keeps ten works, which a popular one's anime
    // and manga can fill.
    search_works(title, {MediaType::novel, MediaType::web_novel, MediaType::nonfiction},
                 std::move(callback));
}

void Client::search_works(const QString& title, QList<MediaType> kinds,
                          Callback<QList<Title>> callback) {
    const int kind = int(kinds.takeFirst());
    get(QStringLiteral("media-deck/get-media-decks"),
        query_of({{"mediaType", QString::number(kind)}, {"titleFilter", title}}), store_.api_key(),
        [this, title, kinds = std::move(kinds),
         callback = std::move(callback)](Failure failure, const QJsonDocument& reply) mutable {
            auto answer = parsed(failure, reply, &parse_works);
            if (answer.value && answer.value->isEmpty() && !kinds.isEmpty()) {
                search_works(title, std::move(kinds), std::move(callback));
                return;
            }
            callback(std::move(answer));
        });
}

void Client::series(int id, Callback<Series> callback) {
    series_page(id, 0, store_.api_key(), {}, std::move(callback));
}

void Client::series_page(int id, int offset, const QString& key, QJsonDocument received,
                         Callback<Series> callback) {
    get(QStringLiteral("media-deck/%1/detail").arg(id),
        query_of({{"pageSize", QStringLiteral("100")}, {"offset", QString::number(offset)}}), key,
        [this, id, offset, key, received = std::move(received),
         callback = std::move(callback)](Failure failure, const QJsonDocument& page) mutable {
            if (failure == Failure::none && !parse_series(page)) {
                failure = Failure::unexpected;
            }
            append_episodes(received, page);
            // An offset that does not grow would ask for the same page forever.
            if (const auto next = next_page(page);
                failure == Failure::none && next && *next > offset) {
                series_page(id, *next, key, std::move(received), std::move(callback));
                return;
            }
            finish<Series>(series_name(id), key, failure, received, &parse_series, callback);
        });
}

void Client::unknown_words(int deck_id, Callback<QList<Word>> callback) {
    const QString key = store_.api_key();
    // A word is left out when any of its senses has an excluded tag, so only
    // tags of names are sent. "fem" and "masc" are not among them: they also mark
    // ordinary words mostly women or men use.
    get(QStringLiteral("media-deck/%1/vocabulary").arg(deck_id),
        query_of({{"limit", QStringLiteral("200")},
                  {"sortBy", QStringLiteral("deckFreq")},
                  {"displayFilter", QStringLiteral("unknown")},
                  {"suspended", QStringLiteral("hide")},
                  {"redundant", QStringLiteral("hide")},
                  {"excludePos",
                   QStringLiteral("surname,given,name-fem,name-masc,person,char,place,station,"
                                  "company,organization,group,product,work,serv,obj,ev,dei,"
                                  "myth,leg,fict,relig,unclass")}}),
        key,
        [this, deck_id, key, callback = std::move(callback)](Failure failure,
                                                             const QJsonDocument& reply) {
            finish<QList<Word>>(words_name(deck_id), key, failure, reply, &parse_words, callback);
        });
}

}  // namespace niratan::jiten
