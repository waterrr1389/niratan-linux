// SPDX-License-Identifier: GPL-3.0-or-later

#include "jimaku_client.h"

#include <QNetworkReply>

#include <algorithm>
#include <memory>
#include <utility>

#include "services/subtitles/subtitle_archive.h"
#include "services/subtitles/subtitle_match.h"

namespace niratan::jimaku {

using namespace std::chrono_literals;
using std::chrono::milliseconds;

namespace {

constexpr auto kTimeout = 20s;
// One request comes back every 2.4 seconds.
constexpr auto kDefaultWait = 2500ms;
constexpr auto kLongestWait = 10s;
constexpr auto kLongestRunWait = 5min;
constexpr int kRunRepeats = 5;
constexpr qint64 kReplyBytes = 8 * 1024 * 1024;
constexpr qint64 kPackBytes = 64 * 1024 * 1024;

Failure failure_of(const QNetworkReply& reply) {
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

QNetworkRequest request_to(const QUrl& url, const QString& api_key) {
    QNetworkRequest request(url);
    request.setTransferTimeout(kTimeout);
    // The key must not follow a redirect to another host.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::SameOriginRedirectPolicy);
    // Jimaku asks clients to say what they are.
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Niratan-Linux"));
    if (!api_key.isEmpty()) {
        request.setRawHeader("Authorization", api_key.toUtf8());
    }
    return request;
}

template <typename Value, typename Parse>
Answer<Value> parsed(Failure failure, const QByteArray& body, Parse parse) {
    if (failure != Failure::none) {
        return {.value = std::nullopt, .failure = failure};
    }
    std::optional<Value> value = parse(body);
    const Failure result = value ? Failure::none : Failure::unexpected;
    return {.value = std::move(value), .failure = result};
}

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
    : QObject(parent), site_(site), store_(std::move(store)) {
    clock_.start();
    timer_.setSingleShot(true);
    connect(&timer_, &QTimer::timeout, this, &Client::send_next);
}

void Client::check_key(const QString& api_key, QObject* context, Callback<int> callback) {
    // One entry at most, so the answer is small.
    get(QStringLiteral("/entries/search"), remote::query_of({{"anilist_id", QStringLiteral("1")}}),
        api_key, context,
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
    get(QStringLiteral("/entries/search"),
        remote::query_of(
            {{"query", search.title},
             {"anime", search.anime ? QStringLiteral("true") : QStringLiteral("false")}}),
        store_.key_file().key(), context,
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
    get(QStringLiteral("/entries/%1").arg(id), {}, store_.key_file().key(), context,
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
        QStringLiteral("/entries/%1/files").arg(entry),
        episode ? remote::query_of({{"episode", QString::number(*episode)}}) : QUrlQuery(),
        store_.key_file().key(), context,
        [callback = std::move(callback)](Failure failure, const QByteArray& body) {
            callback(parsed<QList<RemoteFile>>(failure, body, &parse_files));
        },
        patience);
}

void Client::get(const QString& path, const QUrlQuery& query, const QString& api_key,
                 QObject* context, Received received, Patience patience) {
    QUrl url = site_;
    url.setPath(QStringLiteral("/api") + path);
    url.setQuery(query);
    waiting_.enqueue({request_to(url, api_key), context, std::move(received), patience, 0});
    send_next();
}

milliseconds Client::wait() const {
    return std::max(0ms, ready_at_ - milliseconds(clock_.elapsed()));
}

bool Client::worth_waiting(Patience patience, int repeats) const {
    return patience == Patience::brief ? repeats < 1 && wait() <= kLongestWait
                                       : repeats < kRunRepeats && wait() <= kLongestRunWait;
}

void Client::set_holding(int change) {
    const bool before = waiting();
    holding_ += change;
    if (waiting() != before) {
        emit waitingChanged();
    }
}

void Client::send_next() {
    // Nobody who looks on waits long, not even behind work that does.
    waiting_.removeIf([this](const Request& request) {
        const bool fails = request.context && !worth_waiting(request.patience, 0);
        if (fails) {
            QTimer::singleShot(0, request.context, [received = request.received] {
                received(Failure::rate_limited, {});
            });
        }
        return fails || !request.context;
    });
    while (!running_ && !waiting_.isEmpty()) {
        if (!waiting_.head().context) {
            waiting_.dequeue();
        } else if (wait() > 0ms) {
            timer_.start(wait());
            if (!std::exchange(queue_held_, true)) {
                set_holding(1);
            }
            return;
        } else {
            running_ = waiting_.dequeue();
            receive(running_->request, kReplyBytes, running_->context,
                    [this](const QNetworkReply& reply, Failure failure, const QByteArray& body) {
                        finish(reply, failure, body);
                    });
        }
    }
    if (std::exchange(queue_held_, false)) {
        set_holding(-1);
    }
}

void Client::note_limit(const QNetworkReply& reply, Failure failure) {
    const auto seconds = [&reply](const char* header) -> std::optional<milliseconds> {
        bool number = false;
        const double value = reply.rawHeader(header).toDouble(&number);
        return number && value >= 0 && value < 86400
            ? std::optional(milliseconds(qint64(value * 1000) + 1))
            : std::nullopt;
    };
    const bool used_up = reply.rawHeader("x-ratelimit-remaining").trimmed() == "0";
    if (failure == Failure::rate_limited || used_up) {
        const auto pause = seconds("x-ratelimit-reset-after")
                               .value_or(seconds("retry-after").value_or(kDefaultWait));
        ready_at_ = milliseconds(clock_.elapsed()) + pause;
    }
}

void Client::finish(const QNetworkReply& reply, Failure failure, const QByteArray& body) {
    note_limit(reply, failure);
    Request request = std::move(*running_);
    running_.reset();
    if (failure == Failure::rate_limited && worth_waiting(request.patience, request.repeats)) {
        ++request.repeats;
        waiting_.prepend(std::move(request));
    } else if (request.context) {
        request.received(failure, body);
    }
    send_next();
}

void Client::hold(QObject* context, std::function<void()> resume) {
    // Counted for as long as it is held, also when the context ends it.
    auto* timer = new QTimer(context);
    timer->setSingleShot(true);
    set_holding(1);
    connect(timer, &QObject::destroyed, this, [this] { set_holding(-1); });
    connect(timer, &QTimer::timeout, context, [timer, resume = std::move(resume)] {
        timer->deleteLater();
        resume();
    });
    timer->start(wait());
}

template <typename Finished>
void Client::receive(const QNetworkRequest& request, qint64 limit, QObject* context,
                     Finished finished) {
    QNetworkReply* reply = network_.get(request);
    const auto body = std::make_shared<QByteArray>();
    const auto too_large = std::make_shared<bool>(false);
    connect(reply, &QNetworkReply::readyRead, this, [reply, limit, body, too_large] {
        body->append(reply->read(limit + 1 - body->size()));
        if (body->size() > limit) {
            *too_large = true;
            reply->abort();
        }
    });
    connect(context, &QObject::destroyed, reply, &QNetworkReply::abort);
    connect(reply, &QNetworkReply::finished, this,
            [reply, limit, body, too_large, finished = std::move(finished)] {
                reply->deleteLater();
                if (!*too_large && reply->isOpen()) {
                    body->append(reply->read(limit + 1 - body->size()));
                    *too_large = body->size() > limit;
                }
                finished(*reply, *too_large ? Failure::too_large : failure_of(*reply), *body);
            });
}

void Client::download(const RemoteFile& file, QObject* context, Callback<QByteArray> callback,
                      Patience patience) {
    // Only the address's path is taken from the reply.
    const QUrl named = site_.resolved(QUrl(file.url));
    if (!named.isValid() || named.host() != site_.host()) {
        QTimer::singleShot(0, context, [callback = std::move(callback)] {
            callback({.value = std::nullopt, .failure = Failure::unexpected});
        });
        return;
    }
    QUrl url = site_;
    url.setPath(named.path(QUrl::FullyEncoded), QUrl::StrictMode);
    const bool pack = subtitles::kind_of(file.name) == subtitles::FileKind::pack;
    fetch({.url = url,
           .limit = pack ? kPackBytes : subtitles::ArchiveLimits().file_bytes,
           .with_key = false,
           .patience = patience,
           .repeats = 0},
          context, std::move(callback));
}

void Client::fetch(const Download& download, QObject* context, Callback<QByteArray> callback) {
    receive(request_to(download.url, download.with_key ? store_.key_file().key() : QString()),
            download.limit, context,
            [this, download, context = QPointer(context), callback = std::move(callback)](
                const QNetworkReply& reply, Failure failure, const QByteArray& body) {
                if (!context) {
                    return;
                }
                Download again = download;
                if (failure == Failure::unauthorized && !download.with_key) {
                    again.with_key = true;
                    fetch(again, context, callback);
                    return;
                }
                if (failure == Failure::rate_limited) {
                    note_limit(reply, failure);
                    if (worth_waiting(download.patience, download.repeats)) {
                        ++again.repeats;
                        hold(context,
                             [this, again, context, callback] { fetch(again, context, callback); });
                        return;
                    }
                }
                callback({.value = failure == Failure::none ? std::optional(body) : std::nullopt,
                          .failure = failure});
            });
}

}  // namespace niratan::jimaku
