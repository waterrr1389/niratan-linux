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

Account::Account(const QString& base_url)
    : store_(Store::at_app_roots()), connected_(!store_.api_key().isEmpty()),
      client_(base_url, store_) {}

void Account::refresh() {
    if (busy_ || std::exchange(connect_failed_, false)) {
        return;
    }
    if (const QString key = store_.api_key(); !key.isEmpty()) {
        check(key, false);
        return;
    }
    connected_ = false;
    known_words_ = -1;
    failure_ = Failure::none;
    store_failure_ = StoreFailure::none;
    emit changed();
}

void Account::connect_key(const QString& api_key) {
    if (const QString key = api_key.trimmed(); !key.isEmpty()) {
        check(key, true);
    }
}

void Account::check(const QString& api_key, bool save) {
    busy_ = true;
    connect_failed_ = false;
    failure_ = Failure::none;
    store_failure_ = StoreFailure::none;
    emit changed();
    client_.known_words(api_key,
                        [this, api_key, save, generation = ++generation_](Answer<int> answer) {
                            if (generation != generation_) {
                                return;
                            }
                            busy_ = false;
                            failure_ = answer.failure;
                            if (answer.failure == Failure::unauthorized) {
                                connected_ = false;
                                known_words_ = -1;
                            }
                            if (answer.value) {
                                if (save && !store_.save_api_key(api_key)) {
                                    store_failure_ = StoreFailure::not_saved;
                                } else {
                                    connected_ = true;
                                    known_words_ = *answer.value;
                                }
                            }
                            connect_failed_ = save &&
                                (failure_ != Failure::none || store_failure_ != StoreFailure::none);
                            emit changed();
                        });
}

void Account::disconnect_key() {
    ++generation_;
    busy_ = false;
    connect_failed_ = false;
    connected_ = !store_.clear_api_key();
    known_words_ = -1;
    failure_ = Failure::none;
    store_failure_ = connected_ ? StoreFailure::not_removed : StoreFailure::none;
    emit changed();
}

}  // namespace niratan::jiten
