// SPDX-License-Identifier: GPL-3.0-or-later

#include "site_client.h"

#include <algorithm>
#include <memory>

namespace niratan::remote {

using namespace std::chrono_literals;
using std::chrono::milliseconds;

namespace {

constexpr auto kTimeout = 20s;
// Used when the site refuses a request without saying for how long.
constexpr auto kDefaultWait = 2500ms;
constexpr auto kLongestWait = 10s;
constexpr auto kLongestRunWait = 5min;
constexpr int kRunRepeats = 5;
constexpr qint64 kReplyBytes = 8 * 1024 * 1024;

QNetworkRequest request_to(const QUrl& url, const QByteArray& authorization) {
    QNetworkRequest request(url);
    request.setTransferTimeout(kTimeout);
    // The key must not follow a redirect to another host.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::SameOriginRedirectPolicy);
    // Sites ask clients to say what they are.
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Niratan-Linux"));
    if (!authorization.isEmpty()) {
        request.setRawHeader("Authorization", authorization);
    }
    return request;
}

}  // namespace

SiteClient::SiteClient(const QString& site, QObject* parent) : QObject(parent), site_(site) {
    clock_.start();
    timer_.setSingleShot(true);
    connect(&timer_, &QTimer::timeout, this, &SiteClient::send_next);
}

void SiteClient::get(const QString& path, const QUrlQuery& query, const QByteArray& authorization,
                     QObject* context, Received received, Patience patience) {
    QUrl url = site_;
    url.setPath(path);
    url.setQuery(query);
    waiting_.enqueue({request_to(url, authorization), context, std::move(received), patience, 0});
    send_next();
}

milliseconds SiteClient::wait() const {
    return std::max(0ms, ready_at_ - milliseconds(clock_.elapsed()));
}

bool SiteClient::worth_waiting(Patience patience, int repeats) const {
    return patience == Patience::brief ? repeats < 1 && wait() <= kLongestWait
                                       : repeats < kRunRepeats && wait() <= kLongestRunWait;
}

void SiteClient::set_holding(int change) {
    const bool before = waiting();
    holding_ += change;
    if (waiting() != before) {
        emit waitingChanged();
    }
}

void SiteClient::send_next() {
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

void SiteClient::note_limit(const QNetworkReply& reply, Failure failure) {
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

void SiteClient::finish(const QNetworkReply& reply, Failure failure, const QByteArray& body) {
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

void SiteClient::hold(QObject* context, std::function<void()> resume) {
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

void SiteClient::receive(const QNetworkRequest& request, qint64 limit, QObject* context,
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
            [this, reply, limit, body, too_large, finished = std::move(finished)] {
                reply->deleteLater();
                if (!*too_large && reply->isOpen()) {
                    body->append(reply->read(limit + 1 - body->size()));
                    *too_large = body->size() > limit;
                }
                finished(*reply, *too_large ? Failure::too_large : failure_of(*reply, *body),
                         *body);
            });
}

void SiteClient::fetch(const Download& download, QObject* context, Callback<QByteArray> callback) {
    auto request = request_to(download.url, download.authorization);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, download_redirects());
    receive(request, download.limit, context,
            [this, download, context = QPointer(context), callback = std::move(callback)](
                const QNetworkReply& reply, Failure failure, const QByteArray& body) {
                if (!context) {
                    return;
                }
                if (auto next = follow_up(download, reply, failure)) {
                    ++next->follow_ups;
                    fetch(*next, context, callback);
                    return;
                }
                if (failure == Failure::rate_limited) {
                    note_limit(reply, failure);
                    if (worth_waiting(download.patience, download.repeats)) {
                        Download again = download;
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

}  // namespace niratan::remote
