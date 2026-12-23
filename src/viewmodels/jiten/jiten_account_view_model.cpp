// SPDX-License-Identifier: GPL-3.0-or-later

#include "jiten_account_view_model.h"

#include <QCoreApplication>

#include <utility>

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
        // Jiten's client tells none of these apart from the last.
        case Failure::quota_used_up:
        case Failure::needs_payment:
        case Failure::not_found:
        case Failure::too_large:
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
    : JitenAccountViewModel(jiten::Account::shared(), parent) {}

JitenAccountViewModel::JitenAccountViewModel(std::shared_ptr<jiten::Account> account,
                                             QObject* parent)
    : KeyAccountViewModel(account, &jiten_failure_text, parent), account_(std::move(account)) {}

}  // namespace niratan::viewmodels
