// SPDX-License-Identifier: GPL-3.0-or-later

#include "jimaku_client.h"

#include <QTimer>

#include <utility>

#include "services/jimaku/jimaku_account.h"
#include "services/subtitles/subtitle_archive.h"
#include "services/subtitles/subtitle_match.h"

namespace niratan::jimaku {

namespace {

constexpr qint64 kPackBytes = 64 * 1024 * 1024;

}  // namespace

QString Client::default_url() {
    return QStringLiteral("https://jimaku.cc");
}

QString Client::account_url() {
    return default_url() + QStringLiteral("/account");
}

QString Client::page_url(int entry) {
    return default_url() + QStringLiteral("/entry/%1").arg(entry);
}

Client::Client(const QString& site, Store store, QObject* parent)
    : SiteClient(site, parent), store_(std::move(store)) {}

QByteArray Client::key() const {
    return store_.key_file().key().toUtf8();
}

Failure Client::failure_of(const QNetworkReply& reply, const QByteArray& /*body*/) const {
    const int status = reply.attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    switch (status) {
        case 401:
            return Failure::unauthorized;
        case 404:
            return Failure::not_found;
        case 429:
            return Failure::rate_limited;
        default:
            return reply.error() == QNetworkReply::NoError ? Failure::none : Failure::unreachable;
    }
}

void Client::check_key(const QString& api_key, QObject* context, Callback<int> callback) {
    // One entry at most, so the answer is small.
    get(QStringLiteral("/api/entries/search"),
        remote::query_of({{"anilist_id", QStringLiteral("1")}}), api_key.toUtf8(), context,
        [callback = std::move(callback)](Failure failure, const QByteArray& body) {
            const auto entries = parsed<QList<Entry>>(failure, body, &parse_entries);
            callback({.value = entries.value ? std::optional(0) : std::nullopt,
                      .failure = entries.failure});
        });
}

void Client::find(const QString& title, QObject* context, Callback<QList<Entry>> callback) {
    find_next(searches_for(title), {}, context, std::move(callback));
}

void Client::find_next(QList<Search> searches, QList<Entry> found, QObject* context,
                       Callback<QList<Entry>> callback) {
    if (searches.isEmpty()) {
        QTimer::singleShot(0, context, [found, callback = std::move(callback)] {
            callback({.value = found, .failure = Failure::none});
        });
        return;
    }
    const Search search = searches.takeFirst();
    get(QStringLiteral("/api/entries/search"),
        remote::query_of(
            {{"query", search.title},
             {"anime", search.anime ? QStringLiteral("true") : QStringLiteral("false")}}),
        key(), context,
        [this, context, search, searches = std::move(searches), found = std::move(found),
         callback = std::move(callback)](Failure failure, const QByteArray& body) {
            auto entries = parsed<QList<Entry>>(failure, body, &parse_entries);
            if (!entries.value) {
                callback(std::move(entries));
                return;
            }
            const QList<Entry> all = found + *entries.value;
            const bool same_title = !searches.isEmpty() && searches.first().title == search.title;
            if (same_title || (all.isEmpty() && !searches.isEmpty())) {
                find_next(searches, all, context, callback);
                return;
            }
            callback({.value = all, .failure = Failure::none});
        });
}

void Client::entry(int id, QObject* context, Callback<Entry> callback) {
    get(QStringLiteral("/api/entries/%1").arg(id), {}, key(), context,
        [callback = std::move(callback)](Failure failure, const QByteArray& body) {
            const auto entries = parsed<QList<Entry>>(failure, "[" + body + "]", &parse_entries);
            const bool one = entries.value && entries.value->size() == 1;
            callback({.value = one ? std::optional(entries.value->first()) : std::nullopt,
                      .failure = entries.value && !one ? Failure::unexpected : entries.failure});
        });
}

void Client::files(int entry, std::optional<int> episode, QObject* context,
                   Callback<QList<RemoteFile>> callback, Patience patience) {
    get(
        QStringLiteral("/api/entries/%1/files").arg(entry),
        episode ? remote::query_of({{"episode", QString::number(*episode)}}) : QUrlQuery(), key(),
        context,
        [callback = std::move(callback)](Failure failure, const QByteArray& body) {
            callback(parsed<QList<RemoteFile>>(failure, body, &parse_files));
        },
        patience);
}

void Client::download(const RemoteFile& file, QObject* context, Callback<QByteArray> callback,
                      Patience patience) {
    // Only the address's path is taken from the reply.
    const QUrl named = site().resolved(QUrl(file.url));
    if (!named.isValid() || named.host() != site().host()) {
        QTimer::singleShot(0, context, [callback = std::move(callback)] {
            callback({.value = std::nullopt, .failure = Failure::unexpected});
        });
        return;
    }
    QUrl url = site();
    url.setPath(named.path(QUrl::FullyEncoded), QUrl::StrictMode);
    const bool pack = subtitles::kind_of(file.name) == subtitles::FileKind::pack;
    fetch({.url = url,
           .limit = pack ? kPackBytes : subtitles::ArchiveLimits().file_bytes,
           .authorization = {},
           .patience = patience},
          context, std::move(callback));
}

std::optional<Client::Download>
Client::follow_up(const Download& download, const QNetworkReply& /*reply*/, Failure failure) const {
    if (failure != Failure::unauthorized || !download.authorization.isEmpty()) {
        return std::nullopt;
    }
    Download again = download;
    again.authorization = key();
    return again.authorization.isEmpty() ? std::nullopt : std::optional(again);
}

}  // namespace niratan::jimaku

template class niratan::remote::SiteAccount<niratan::jimaku::Store, niratan::jimaku::Client>;
