// SPDX-License-Identifier: GPL-3.0-or-later

#include "key_account_view_model.h"

#include <utility>

namespace niratan::viewmodels {

using remote::KeyAccount;

KeyAccountViewModel::KeyAccountViewModel(std::shared_ptr<KeyAccount> account,
                                         FailureText failure_text, QObject* parent)
    : QObject(parent), account_(std::move(account)), failure_text_(std::move(failure_text)) {
    connect(account_.get(), &KeyAccount::changed, this, &KeyAccountViewModel::changed);
}

QString KeyAccountViewModel::error() const {
    switch (account_->store_failure()) {
        case KeyAccount::StoreFailure::not_saved:
            return tr("The API key could not be saved.");
        case KeyAccount::StoreFailure::not_removed:
            return tr("The API key could not be removed.");
        case KeyAccount::StoreFailure::none:
            break;
    }
    return failure_text_(account_->failure());
}

void KeyAccountViewModel::refresh() {
    account_->refresh();
}

void KeyAccountViewModel::connectAccount(const QString& api_key) {
    account_->connect_key(api_key);
}

void KeyAccountViewModel::disconnectAccount() {
    account_->disconnect_key();
}

}  // namespace niratan::viewmodels
