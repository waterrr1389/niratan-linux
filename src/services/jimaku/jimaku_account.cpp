// SPDX-License-Identifier: GPL-3.0-or-later

#include "jimaku_account.h"

#include <utility>

namespace niratan::jimaku {

std::shared_ptr<Account> Account::shared(const QString& site) {
    static std::weak_ptr<Account> live;
    auto account = live.lock();
    if (!account) {
        account.reset(new Account(Store::at_data_root(), site));
        live = account;
    }
    return account;
}

Account::Account(Store store, const QString& site)
    : KeyAccount(!store.key_file().key().isEmpty()), store_(std::move(store)),
      client_(site, store_) {}

void Account::ask(const QString& api_key, Checked checked) {
    client_.check_key(api_key, this, std::move(checked));
}

}  // namespace niratan::jimaku
