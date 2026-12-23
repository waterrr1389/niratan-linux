// SPDX-License-Identifier: GPL-3.0-or-later

#include "jimaku_account_view_model.h"

#include "services/jimaku/jimaku_account.h"
#include "subtitle_texts.h"

namespace niratan::viewmodels {

JimakuAccountViewModel::JimakuAccountViewModel(QObject* parent)
    : KeyAccountViewModel(
          jimaku::Account::shared(),
          [](remote::Failure failure) { return failure_text(QStringLiteral("Jimaku"), failure); },
          parent) {}

QString JimakuAccountViewModel::account_url() const {
    return jimaku::Client::account_url();
}

}  // namespace niratan::viewmodels
