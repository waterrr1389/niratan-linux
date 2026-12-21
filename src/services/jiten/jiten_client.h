// SPDX-License-Identifier: GPL-3.0-or-later
//
// jiten.moe's web API, with the account's API key. Only GET requests are sent,
// so nothing here can change the account.
//
// A work and its words are saved as they arrive. The caller shows the saved copy
// first and asks the site again only once it is old, so the site is asked for
// little. The titles a user searches for are the only thing sent.
//
// Jiten treats a wrong key as no key at all and then answers without the
// account's figures, so known_words(), which needs an account, is the way to
// check one.

#pragma once

#include <QDateTime>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QUrlQuery>

#include <chrono>
#include <functional>
#include <optional>

#include "services/jiten/jiten_models.h"
#include "services/jiten/jiten_store.h"

namespace niratan::jiten {

enum class Failure {
    none,
    // The key is missing, wrong or was replaced.
    unauthorized,
    // Too many requests, or too many works in one day.
    rate_limited,
    unreachable,
    // A reply this version does not understand.
    unexpected,
};

template <typename Value> struct Answer {
    std::optional<Value> value;
    Failure failure = Failure::none;
};

template <typename Value> struct Saved {
    Value value;
    QDateTime saved_at;

    // Kept for longer than a day.
    bool old() const;
};

class Client : public QObject {
    Q_OBJECT

   public:
    template <typename Value> using Callback = std::function<void(Answer<Value>)>;

    static QString default_url();
    // The page a browser shows of a work or one of its episodes.
    static QString page_url(int id);

    Client(QString base_url, Store store, QObject* parent = nullptr);

    std::optional<Saved<Series>> saved_series(int id) const;
    std::optional<Saved<QList<Word>>> saved_unknown_words(int deck_id) const;

    // Each callback runs once, later, unless the client is destroyed first.
    void known_words(const QString& api_key, Callback<int> callback);
    void search(const QString& title, Callback<QList<Title>> callback);
    // Novels, or else web novels, or else nonfiction.
    void search_books(const QString& title, Callback<QList<Title>> callback);
    void series(int id, Callback<Series> callback);
    // The deck's words the account neither knows nor is learning, without those
    // that teach little (see parse_words).
    void unknown_words(int deck_id, Callback<QList<Word>> callback);

   private:
    using Reply = std::function<void(Failure, QJsonDocument)>;
    template <typename Value> using Parser = std::optional<Value> (*)(const QJsonDocument& reply);

    void search_works(const QString& title, QList<MediaType> kinds,
                      Callback<QList<Title>> callback);
    void get(const QString& path, const QUrlQuery& query, const QString& api_key, Reply reply);
    template <typename Value>
    std::optional<Saved<Value>> saved(const QString& name, Parser<Value> parse) const;
    // Saves a reply to a request sent with `key` and hands on what it says.
    template <typename Value>
    void finish(const QString& name, const QString& key, Failure failure,
                const QJsonDocument& reply, Parser<Value> parse, const Callback<Value>& callback);
    // Asks for the work's episodes from `offset` on and adds them to `received`.
    void series_page(int id, int offset, const QString& key, QJsonDocument received,
                     Callback<Series> callback);

    QString base_url_;
    Store store_;
    QNetworkAccessManager network_;
};

template <typename Value> bool Saved<Value>::old() const {
    return saved_at <= QDateTime::currentDateTime() - std::chrono::hours(24);
}

}  // namespace niratan::jiten
