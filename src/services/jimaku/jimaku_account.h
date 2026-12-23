// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Jimaku account of the process (see remote::KeyAccount) and its client.
//
// shared() returns the live account or creates it for the current data root;
// main keeps it from start to exit, so a check runs to its end after the page
// that asked has gone, and every request goes through one client, which keeps
// to the site's limit.

#pragma once

#include <QString>

#include <memory>

#include "services/jimaku/jimaku_client.h"
#include "services/jimaku/jimaku_store.h"
#include "services/remote/key_account.h"

namespace niratan::jimaku {

class Account : public remote::KeyAccount {
    Q_OBJECT

   public:
    // site is the address a newly created account asks.
    static std::shared_ptr<Account> shared(const QString& site = Client::default_url());

    Client& client() { return client_; }
    Store& store() { return store_; }

   private:
    Account(Store store, const QString& site);

    QString stored_key() const override { return store_.key_file().key(); }
    bool save_key(const QString& api_key) override { return store_.key_file().save(api_key); }
    bool clear_key() override { return store_.key_file().clear(); }
    void ask(const QString& api_key, Checked checked) override;

    Store store_;
    // Last, so that it is destroyed, with its requests, before the store.
    Client client_;
};

}  // namespace niratan::jimaku
