// SPDX-License-Identifier: GPL-3.0-or-later
//
// Asking a site's web API with the user's key. Only GET requests are sent, so
// nothing here can change the site.
//
// API requests go out one after another and wait while the site takes none; one
// that is refused for that reason is sent once more. For a user who looks on, a
// wait longer than a few seconds ends in rate_limited instead;
// Patience::long_run waits it out and tries more often, for work that takes its
// time. A process therefore has one client for a site.
//
// Every request names a `context`: when that is destroyed the request ends and
// its callback never runs. Otherwise a callback runs once, later. No reply is
// read beyond its limit.

#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QObject>
#include <QPointer>
#include <QQueue>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>

#include <chrono>
#include <functional>
#include <optional>
#include <utility>

#include "services/remote/remote_answer.h"

namespace niratan::remote {

enum class Patience { brief, long_run };

template <typename Value> using Callback = std::function<void(Answer<Value>)>;

// The answer `parse` reads from a reply; one it cannot read is unexpected.
template <typename Value, typename Parse>
Answer<Value> parsed(Failure failure, const QByteArray& body, Parse parse) {
    if (failure != Failure::none) {
        return {.value = std::nullopt, .failure = failure};
    }
    std::optional<Value> value = parse(body);
    const Failure result = value ? Failure::none : Failure::unexpected;
    return {.value = std::move(value), .failure = result};
}

class SiteClient : public QObject {
    Q_OBJECT

   public:
    // Something is held back until the site takes requests again.
    bool waiting() const { return holding_ > 0; }

   signals:
    void waitingChanged();

   protected:
    using Received = std::function<void(Failure, const QByteArray& body)>;

    struct Download {
        QUrl url;
        qint64 limit = 0;
        // Sent as the header of that name; empty sends none.
        QByteArray authorization;
        Patience patience = Patience::brief;
        int repeats = 0;
        int follow_ups = 0;
    };

    SiteClient(const QString& site, QObject* parent);

    const QUrl& site() const { return site_; }

    // What went wrong, told from the reply and its text.
    virtual Failure failure_of(const QNetworkReply& reply, const QByteArray& body) const = 0;
    // What to ask instead of accepting this end of a download; nullopt accepts
    // it. `follow_ups` counts how often that was done.
    virtual std::optional<Download> follow_up(const Download& download, const QNetworkReply& reply,
                                              Failure failure) const = 0;
    // How a download's request treats redirects. Whatever this says, a key
    // never follows one to another host.
    virtual QNetworkRequest::RedirectPolicy download_redirects() const = 0;

    void get(const QString& path, const QUrlQuery& query, const QByteArray& authorization,
             QObject* context, Received received, Patience patience = Patience::brief);
    void fetch(const Download& download, QObject* context, Callback<QByteArray> callback);

   private:
    using Finished =
        std::function<void(const QNetworkReply& reply, Failure failure, const QByteArray& body)>;

    struct Request {
        QNetworkRequest request;
        QPointer<QObject> context;
        Received received;
        Patience patience = Patience::brief;
        int repeats = 0;
    };

    void send_next();
    // Holds `resume` back for as long as the site asks, unless `context` goes.
    void hold(QObject* context, std::function<void()> resume);
    void set_holding(int change);
    // Whether a request refused `repeats` times before goes out again.
    bool worth_waiting(Patience patience, int repeats) const;
    void finish(const QNetworkReply& reply, Failure failure, const QByteArray& body);
    // Reads at most `limit` bytes of the reply.
    void receive(const QNetworkRequest& request, qint64 limit, QObject* context, Finished finished);
    void note_limit(const QNetworkReply& reply, Failure failure);
    std::chrono::milliseconds wait() const;

    QUrl site_;
    QNetworkAccessManager network_;
    QQueue<Request> waiting_;
    std::optional<Request> running_;
    int holding_ = 0;
    bool queue_held_ = false;
    // No API request goes out before clock_ reaches it.
    std::chrono::milliseconds ready_at_{0};
    QElapsedTimer clock_;
    QTimer timer_;
};

}  // namespace niratan::remote
