// SPDX-License-Identifier: GPL-3.0-or-later

#include "jimaku_account_view_model.h"

#include <QCoreApplication>

#include "services/jimaku/jimaku_account.h"

namespace niratan::viewmodels {

using remote::Failure;

QString jimaku_failure_text(Failure failure) {
    const auto text = [](const char* source) {
        return QCoreApplication::translate("Jimaku", source);
    };
    switch (failure) {
        case Failure::unauthorized:
            return text("Jimaku did not accept the API key.");
        case Failure::rate_limited:
            return text("Jimaku has had enough requests for now. Try again in a minute.");
        case Failure::not_found:
            return text("Jimaku no longer has this.");
        case Failure::too_large:
            return text("The file is larger than a subtitle should be.");
        case Failure::unreachable:
            return text("Jimaku could not be reached.");
        case Failure::unexpected:
            return text("Jimaku sent an answer this version does not understand.");
        case Failure::none:
            break;
    }
    return {};
}

JimakuAccountViewModel::JimakuAccountViewModel(QObject* parent)
    : KeyAccountViewModel(jimaku::Account::shared(), &jimaku_failure_text, parent) {}

QString JimakuAccountViewModel::account_url() const {
    return jimaku::Client::account_url();
}

}  // namespace niratan::viewmodels
