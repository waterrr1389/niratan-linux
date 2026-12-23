// SPDX-License-Identifier: GPL-3.0-or-later

#include "jiten_account.h"

#include <utility>

namespace niratan::jiten {

std::shared_ptr<Account> Account::shared(const QString& base_url) {
    static std::weak_ptr<Account> live;
    if (auto account = live.lock()) {
        return account;
    }
    std::shared_ptr<Account> account(new Account(base_url));
    live = account;
    return account;
}

Account::Account(const QString& base_url) : Account(Store::at_app_roots(), base_url) {}

Account::Account(Store store, const QString& base_url)
    : KeyAccount(!store.api_key().isEmpty()), store_(std::move(store)), client_(base_url, store_) {}

void Account::ask(const QString& api_key, Checked checked) {
    client_.known_words(api_key, std::move(checked));
}

}  // namespace niratan::jiten
