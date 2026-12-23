// SPDX-License-Identifier: GPL-3.0-or-later

#include "subdl_client.h"

#include <QRegularExpression>
#include <QSet>

#include <utility>

#include "services/subdl/subdl_account.h"

namespace niratan::subdl {
namespace {

constexpr qint64 kArchiveBytes = 64 * 1024 * 1024;
// The most a reply lists at once.
constexpr int kPerPage = 30;
constexpr int kMostRedirects = 3;

// SubDL refuses titles with these, and takes a space for them.
QString accepted_title(QString title) {
    static const QRegularExpression unsafe(QStringLiteral(R"([<>{}\[\]'"`´’;\\/])"));
    return title.replace(unsafe, QStringLiteral(" ")).simplified();
}

}  // namespace

QString Client::default_url() {
    return QStringLiteral("https://api.subdl.com");
}

QString Client::account_url() {
    return QStringLiteral("https://subdl.com/panel/api");
}

Client::Client(const QString& site, Store store, QObject* parent)
    : SiteClient(site, parent), store_(std::move(store)) {}

QByteArray Client::authorization(const QString& api_key) {
    return api_key.isEmpty() ? QByteArray() : "Bearer " + api_key.toUtf8();
}

Failure Client::failure_of(const QNetworkReply& reply, const QByteArray& body) const {
    const int status = reply.attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QString code = error_code(body);
    const bool about_key =
        code.contains(u"auth") || code.contains(u"key") || code == u"download_token_required";
    switch (status) {
        // A name or title SubDL refuses to look for is one it does not have.
        case 400:
        case 422:
            return Failure::not_found;
        case 401:
            return Failure::unauthorized;
        case 402:
            return Failure::needs_payment;
        case 403:
            // Without such a word it is a gate in front of the site, which says
            // nothing about the key.
            return about_key ? Failure::unauthorized : Failure::unreachable;
        case 404:
            return Failure::not_found;
        case 429:
            return code.contains(u"quota") || code.contains(u"daily") ||
                    code.contains(u"limit_exceeded")
                ? Failure::quota_used_up
                : Failure::rate_limited;
        case 503:
            return code == u"service_busy" ? Failure::rate_limited : Failure::unreachable;
        default:
            break;
    }
    if (status >= 300 && status < 400) {
        return Failure::unexpected;
    }
    return reply.error() == QNetworkReply::NoError ? Failure::none : Failure::unreachable;
}

void Client::check_key(const QString& api_key, QObject* context, Callback<int> callback) {
    get(QStringLiteral("/api/v2/me"), {}, authorization(api_key), context,
        [callback = std::move(callback)](Failure failure, const QByteArray& body) {
            callback(remote::parsed<int>(failure, body, &parse_account));
        });
}

void Client::find(const QString& path, const QUrlQuery& query, QObject* context,
                  Callback<QList<subtitles::Entry>> callback) {
    get(path, query, authorization(), context,
        [callback = std::move(callback)](Failure failure, const QByteArray& body) {
            if (failure == Failure::not_found) {
                callback({.value = QList<subtitles::Entry>(), .failure = Failure::none});
                return;
            }
            callback(remote::parsed<QList<subtitles::Entry>>(failure, body, &parse_entries));
        });
}

void Client::find_by_file_name(const QString& file_name, QObject* context,
                               Callback<QList<subtitles::Entry>> callback) {
    // "local" keeps the one AI search a free account has a month.
    find(QStringLiteral("/api/v2/files/search"),
         remote::query_of({{"filename", file_name},
                           {"languages", QStringLiteral("en")},
                           {"engine", QStringLiteral("local")},
                           {"subs_per_page", QStringLiteral("1")}}),
         context, std::move(callback));
}

void Client::find_by_title(const QString& title, QObject* context,
                           Callback<QList<subtitles::Entry>> callback) {
    find(QStringLiteral("/api/v2/movies/search"),
         remote::query_of({{"q", accepted_title(title)}, {"limit", QStringLiteral("30")}}), context,
         std::move(callback));
}

void Client::files(const Listing& listing, QObject* context,
                   Callback<QList<subtitles::SiteFile>> callback, Patience patience) {
    const auto in_form = [listing](bool prefixed) {
        Listing result = listing;
        result.entry = (prefixed ? QStringLiteral("sd") : QString()) + entry_number(listing.entry);
        return result;
    };
    const bool prefixed = prefixed_ids_.value_or(listing.entry.startsWith(u"sd"));
    using Files = QList<subtitles::SiteFile>;
    files_from(
        in_form(prefixed), 1, {}, context,
        [this, other = in_form(!prefixed), context, callback = std::move(callback),
         patience](Answer<Files> first) {
            const auto of_the_form = [](const Answer<Files>& answer) {
                return answer.value
                    ? answer.value->isEmpty()
                    : answer.failure == Failure::not_found || answer.failure == Failure::unexpected;
            };
            if (prefixed_ids_ && first.failure == Failure::not_found) {
                first = {.value = Files(), .failure = Failure::none};
            }
            if (prefixed_ids_ || !of_the_form(first)) {
                callback(std::move(first));
                return;
            }
            files_from(
                other, 1, {}, context,
                [first = std::move(first), of_the_form, callback](Answer<Files> second) {
                    // An empty list says more than a refusal of the other form.
                    const bool take_first = of_the_form(second) && !second.value &&
                        (first.value || second.failure == Failure::not_found);
                    callback(take_first ? first : std::move(second));
                },
                patience);
        },
        patience);
}

void Client::files_from(const Listing& listing, int page, QList<subtitles::SiteFile> found,
                        QObject* context, Callback<QList<subtitles::SiteFile>> callback,
                        Patience patience) {
    auto query =
        remote::query_of({{"sd_id", listing.entry},
                          {"type", listing.movie ? QStringLiteral("movie") : QStringLiteral("tv")},
                          {"languages", QStringLiteral("en")},
                          {"unpack", QStringLiteral("1")},
                          {"subs_per_page", QString::number(kPerPage)}});
    if (listing.season) {
        query.addQueryItem(QStringLiteral("season"), QString::number(*listing.season));
    }
    if (listing.episode) {
        query.addQueryItem(QStringLiteral("episode"), QString::number(*listing.episode));
    }
    if (listing.packs_only) {
        query.addQueryItem(QStringLiteral("full_season"), QStringLiteral("1"));
    }
    if (page > 1) {
        query.addQueryItem(QStringLiteral("page"), QString::number(page));
    }
    get(
        QStringLiteral("/api/v2/subtitles/search"), query, authorization(), context,
        [this, listing, page, found = std::move(found), context, callback = std::move(callback),
         patience](Failure failure, const QByteArray& body) {
            if (failure == Failure::not_found && page > 1) {
                callback({.value = found, .failure = Failure::none});
                return;
            }
            const auto answer = remote::parsed<Page>(failure, body, &parse_files);
            if (!answer.value) {
                callback({.value = std::nullopt, .failure = answer.failure});
                return;
            }
            if (answer.value->listed > 0) {
                prefixed_ids_ = listing.entry.startsWith(u"sd");
            }
            QList<subtitles::SiteFile> all = found;
            QSet<QString> known;
            for (const auto& file : found) {
                known.insert(file.address);
            }
            for (const auto& file : answer.value->files) {
                if (!known.contains(file.address)) {
                    known.insert(file.address);
                    all.append(file);
                }
            }
            // A page with nothing new is the first one again.
            const bool more = answer.value->listed >= kPerPage && all.size() > found.size() &&
                page < answer.value->pages.value_or(listing.most_pages);
            if (more && page < listing.most_pages) {
                files_from(listing, page + 1, all, context, callback, patience);
                return;
            }
            callback({.value = std::move(all), .failure = Failure::none});
        },
        patience);
}

void Client::download(const QString& address, QObject* context, Callback<QByteArray> callback,
                      Patience patience) {
    QUrl url = site();
    url.setPath(QStringLiteral("/api/v2/subtitles/%1/download").arg(address));
    url.setQuery(remote::query_of({{"format", QStringLiteral("zip")}}));
    fetch({.url = url,
           .limit = kArchiveBytes,
           .authorization = authorization(),
           .patience = patience},
          context, std::move(callback));
}

std::optional<Client::Download>
Client::follow_up(const Download& download, const QNetworkReply& reply, Failure /*failure*/) const {
    const QUrl target = reply.attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
    if (target.isEmpty() || download.follow_ups >= kMostRedirects) {
        return std::nullopt;
    }
    Download next = download;
    next.url = download.url.resolved(target);
    const auto same = [&next](const QUrl& other) {
        return next.url.scheme() == other.scheme() && next.url.host() == other.host() &&
            next.url.port() == other.port();
    };
    if (!same(site())) {
        next.authorization.clear();
    }
    // Never from an encrypted address to a plain one.
    return next.url.scheme() == site().scheme() ? std::optional(next) : std::nullopt;
}

}  // namespace niratan::subdl

template class niratan::remote::SiteAccount<niratan::subdl::Store, niratan::subdl::Client>;
