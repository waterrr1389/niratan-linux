// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jimaku's web API, with the account's API key. Only GET requests are sent, so
// nothing here can change the site. The titles a user searches for are the only
// thing sent about them.
//
// Jimaku allows an address 25 requests a minute and says in each reply how many
// are left. API requests go out one after another and wait when none is left;
// one that is refused all the same is sent once more. For a user who looks on, a
// wait longer than a few seconds ends in rate_limited instead; Patience::long_run
// waits it out and tries more often, for work that takes its time. The process
// therefore has one client (see Account).
//
// The key goes to the API alone. A file is asked for without it, and with it
// only once the site has refused; an address on another host is never asked.
//
// Every request names a `context`: when that is destroyed the request ends and
// its callback never runs. Otherwise a callback runs once, later.

#pragma once

#include <QElapsedTimer>
#include <QNetworkAccessManager>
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

#include "services/jimaku/jimaku_models.h"
#include "services/jimaku/jimaku_store.h"
#include "services/remote/remote_answer.h"

namespace niratan::jimaku {

using remote::Answer;
using remote::Failure;

enum class Patience { brief, long_run };

class Client : public QObject {
    Q_OBJECT

   public:
    template <typename Value> using Callback = std::function<void(Answer<Value>)>;

    static QString default_url();
    // Where a user makes an API key, and the page a browser shows of an entry.
    static QString account_url();
    static QString page_url(int entry);

    Client(const QString& site, Store store, QObject* parent = nullptr);

    // Asks whether the site takes this key, which need not be the stored one.
    // The value says nothing.
    void check_key(const QString& api_key, QObject* context, Callback<int> callback);
    // The entries, anime and others, of the first title in searches_for(title)
    // that has any; an empty list when none does.
    void find(const QString& title, QObject* context, Callback<QList<Entry>> callback);
    void entry(int id, QObject* context, Callback<Entry> callback);
    // With an episode, the files the site takes for it. It also knows ranges
    // and sequels numbered on from the season before.
    void files(int entry, std::optional<int> episode, QObject* context,
               Callback<QList<RemoteFile>> callback, Patience patience = Patience::brief);
    void download(const RemoteFile& file, QObject* context, Callback<QByteArray> callback,
                  Patience patience = Patience::brief);

    // Something is held back until the site takes requests again.
    bool waiting() const { return holding_ > 0; }

   signals:
    void waitingChanged();

   private:
    using Received = std::function<void(Failure, const QByteArray& body)>;

    struct Request {
        QNetworkRequest request;
        QPointer<QObject> context;
        Received received;
        Patience patience = Patience::brief;
        int repeats = 0;
    };

    struct Download {
        QUrl url;
        qint64 limit = 0;
        bool with_key = false;
        Patience patience = Patience::brief;
        int repeats = 0;
    };

    void find_next(QList<Search> searches, QList<Entry> found, QObject* context,
                   Callback<QList<Entry>> callback);
    void get(const QString& path, const QUrlQuery& query, const QString& api_key, QObject* context,
             Received received, Patience patience = Patience::brief);
    void send_next();
    // Holds `resume` back for as long as the site asks, unless `context` goes.
    void hold(QObject* context, std::function<void()> resume);
    void set_holding(int change);
    // Whether a request refused `repeats` times before goes out again.
    bool worth_waiting(Patience patience, int repeats) const;
    void finish(const QNetworkReply& reply, Failure failure, const QByteArray& body);
    // Reads at most `limit` bytes of the reply.
    template <typename Finished>
    void receive(const QNetworkRequest& request, qint64 limit, QObject* context, Finished finished);
    void fetch(const Download& download, QObject* context, Callback<QByteArray> callback);
    void note_limit(const QNetworkReply& reply, Failure failure);
    std::chrono::milliseconds wait() const;

    QUrl site_;
    Store store_;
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

}  // namespace niratan::jimaku
