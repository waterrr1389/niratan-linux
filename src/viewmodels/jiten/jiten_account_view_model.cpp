// SPDX-License-Identifier: GPL-3.0-or-later

#include "jiten_account_view_model.h"

#include <QCoreApplication>

namespace niratan::viewmodels {

using jiten::Failure;

QString jiten_failure_text(Failure failure) {
    const auto text = [](const char* source) {
        return QCoreApplication::translate("Jiten", source);
    };
    switch (failure) {
        case Failure::unauthorized:
            return text("Jiten did not accept the API key. It stops working when a new one is "
                        "generated.");
        case Failure::rate_limited:
            return text("Jiten has had enough requests for now. Try again later.");
        case Failure::unreachable:
            return text("Jiten could not be reached.");
        case Failure::unexpected:
            return text("Jiten sent an answer this version does not understand.");
        case Failure::none:
            break;
    }
    return {};
}

JitenAccountViewModel::JitenAccountViewModel(QObject* parent)
    : QObject(parent), account_(jiten::Account::shared()) {
    connect(account_.get(), &jiten::Account::changed, this, &JitenAccountViewModel::changed);
}

QString JitenAccountViewModel::error() const {
    switch (account_->store_failure()) {
        case jiten::Account::StoreFailure::not_saved:
            return tr("The API key could not be saved.");
        case jiten::Account::StoreFailure::not_removed:
            return tr("The API key could not be removed.");
        case jiten::Account::StoreFailure::none:
            break;
    }
    return jiten_failure_text(account_->failure());
}

void JitenAccountViewModel::refresh() {
    account_->refresh();
}

void JitenAccountViewModel::connectAccount(const QString& api_key) {
    account_->connect_key(api_key);
}

void JitenAccountViewModel::disconnectAccount() {
    account_->disconnect_key();
}

}  // namespace niratan::viewmodels
