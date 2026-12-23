// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Jiten account of the process: the stored API key and the last check of
// one. A key is stored only once Jiten has accepted it.
//
// shared() returns the live account or creates it for the current data root;
// main keeps it from start to exit, so a check runs to its end and its outcome
// stays known after the page that asked has gone. A newer connect or
// disconnect drops the answer to an older one.

#pragma once

#include <QObject>
#include <QString>

#include <memory>

#include "services/jiten/jiten_client.h"
#include "services/jiten/jiten_store.h"

namespace niratan::jiten {

class Account : public QObject {
    Q_OBJECT

   public:
    enum class StoreFailure { none, not_saved, not_removed };

    // base_url is the address a newly created account asks.
    static std::shared_ptr<Account> shared(const QString& base_url = Client::default_url());

    // A key is stored and Jiten has not refused it. A refused key stays stored
    // until another one replaces it.
    bool connected() const { return connected_; }
    bool busy() const { return busy_; }
    // The number of words Jiten counts as known or being learned, -1 until it
    // has answered.
    int known_words() const { return known_words_; }
    Failure failure() const { return failure_; }
    StoreFailure store_failure() const { return store_failure_; }

    // For a page that opens: asks for the stored key's account. A running
    // check goes on instead, and the first page after a failed connect() finds
    // that failure.
    void refresh();
    void connect_key(const QString& api_key);
    void disconnect_key();

   signals:
    void changed();

   private:
    explicit Account(const QString& base_url);

    void check(const QString& api_key, bool save);

    Store store_;
    bool connected_ = false;
    bool busy_ = false;
    bool connect_failed_ = false;
    int known_words_ = -1;
    Failure failure_ = Failure::none;
    StoreFailure store_failure_ = StoreFailure::none;
    // Drops an answer about a key that was replaced or removed meanwhile.
    quint64 generation_ = 0;
    // Last, so that it is destroyed, with its requests, before the state their
    // answers change.
    Client client_;
};

}  // namespace niratan::jiten
