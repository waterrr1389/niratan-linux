// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Jiten account of the process (see remote::KeyAccount).
//
// shared() returns the live account or creates it for the current data root;
// main keeps it from start to exit, so a check runs to its end and its outcome
// stays known after the page that asked has gone.

#pragma once

#include <QString>

#include <memory>

#include "services/jiten/jiten_client.h"
#include "services/jiten/jiten_store.h"
#include "services/remote/key_account.h"

namespace niratan::jiten {

class Account : public remote::KeyAccount {
    Q_OBJECT

   public:
    // base_url is the address a newly created account asks.
    static std::shared_ptr<Account> shared(const QString& base_url = Client::default_url());

    // The number of words Jiten counts as known or being learned, -1 until it
    // has answered.
    int known_words() const { return figure(); }

   private:
    explicit Account(const QString& base_url);
    Account(Store store, const QString& base_url);

    QString stored_key() const override { return store_.api_key(); }
    bool save_key(const QString& api_key) override { return store_.save_api_key(api_key); }
    bool clear_key() override { return store_.clear_api_key(); }
    void ask(const QString& api_key, Checked checked) override;

    Store store_;
    // Last, so that it is destroyed, with its requests, before the store.
    Client client_;
};

}  // namespace niratan::jiten
