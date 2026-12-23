// SPDX-License-Identifier: GPL-3.0-or-later
//
// The account of the process on a site (see KeyAccount) and its client.
//
// shared() returns the live account or creates it for the current data root;
// main keeps it from start to exit, so a check runs to its end after the page
// that asked has gone, and every request goes through one client, which keeps
// to the site's limit.
//
// Client has default_url(), a constructor from the address and the store, and
// check_key(). Each site instantiates the class in its client's source file, so
// that the process has one of it.

#pragma once

#include <QString>

#include <memory>
#include <utility>

#include "services/remote/key_account.h"

namespace niratan::remote {

template <typename Store, typename Client> class SiteAccount : public KeyAccount {
   public:
    // site is the address a newly created account asks.
    static std::shared_ptr<SiteAccount> shared(const QString& site = Client::default_url()) {
        static std::weak_ptr<SiteAccount> live;
        auto account = live.lock();
        if (!account) {
            account.reset(new SiteAccount(Store::at_data_root(), site));
            live = account;
        }
        return account;
    }

    Client& client() { return client_; }
    Store& store() { return store_; }

   private:
    SiteAccount(Store store, const QString& site)
        : KeyAccount(!store.key_file().key().isEmpty()), store_(std::move(store)),
          client_(site, store_) {}

    QString stored_key() const override { return store_.key_file().key(); }
    bool save_key(const QString& api_key) override { return store_.key_file().save(api_key); }
    bool clear_key() override { return store_.key_file().clear(); }
    void ask(const QString& api_key, Checked checked) override {
        client_.check_key(api_key, this, std::move(checked));
    }

    Store store_;
    // Last, so that it is destroyed, with its requests, before the store.
    Client client_;
};

}  // namespace niratan::remote
