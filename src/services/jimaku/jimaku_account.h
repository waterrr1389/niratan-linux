// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Jimaku account of the process (see remote::SiteAccount).

#pragma once

#include "services/jimaku/jimaku_client.h"
#include "services/jimaku/jimaku_store.h"
#include "services/remote/site_account.h"

namespace niratan::jimaku {

using Account = remote::SiteAccount<Store, Client>;

}  // namespace niratan::jimaku

extern template class niratan::remote::SiteAccount<niratan::jimaku::Store, niratan::jimaku::Client>;
