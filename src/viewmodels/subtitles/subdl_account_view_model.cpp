// SPDX-License-Identifier: GPL-3.0-or-later

#include "subdl_account_view_model.h"

#include "services/subdl/subdl_account.h"
#include "subtitle_texts.h"

namespace niratan::viewmodels {

SubdlAccountViewModel::SubdlAccountViewModel(QObject* parent)
    : KeyAccountViewModel(
          subdl::Account::shared(),
          [](remote::Failure failure) { return failure_text(QStringLiteral("SubDL"), failure); },
          parent) {}

QString SubdlAccountViewModel::account_url() const {
    return subdl::Client::account_url();
}

int SubdlAccountViewModel::downloads_left() const {
    return account().figure();
}

}  // namespace niratan::viewmodels
