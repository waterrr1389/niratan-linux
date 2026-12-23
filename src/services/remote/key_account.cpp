// SPDX-License-Identifier: GPL-3.0-or-later

#include "key_account.h"

#include <utility>

namespace niratan::remote {

void KeyAccount::refresh() {
    if (busy_ || std::exchange(connect_failed_, false)) {
        return;
    }
    if (const QString key = stored_key(); !key.isEmpty()) {
        check(key, false);
        return;
    }
    connected_ = false;
    figure_ = -1;
    failure_ = Failure::none;
    store_failure_ = StoreFailure::none;
    emit changed();
}

void KeyAccount::connect_key(const QString& api_key) {
    if (const QString key = api_key.trimmed(); !key.isEmpty()) {
        check(key, true);
    }
}

void KeyAccount::check(const QString& api_key, bool save) {
    busy_ = true;
    connect_failed_ = false;
    failure_ = Failure::none;
    store_failure_ = StoreFailure::none;
    emit changed();
    ask(api_key, [this, api_key, save, generation = ++generation_](Answer<int> answer) {
        if (generation != generation_) {
            return;
        }
        busy_ = false;
        failure_ = answer.failure;
        if (answer.failure == Failure::unauthorized) {
            connected_ = false;
            figure_ = -1;
        }
        if (answer.value) {
            if (save && !save_key(api_key)) {
                store_failure_ = StoreFailure::not_saved;
            } else {
                connected_ = true;
                figure_ = *answer.value;
            }
        }
        connect_failed_ =
            save && (failure_ != Failure::none || store_failure_ != StoreFailure::none);
        emit changed();
    });
}

void KeyAccount::disconnect_key() {
    ++generation_;
    busy_ = false;
    connect_failed_ = false;
    connected_ = !clear_key();
    figure_ = -1;
    failure_ = Failure::none;
    store_failure_ = connected_ ? StoreFailure::not_removed : StoreFailure::none;
    emit changed();
}

}  // namespace niratan::remote
