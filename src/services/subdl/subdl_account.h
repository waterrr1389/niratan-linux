// SPDX-License-Identifier: GPL-3.0-or-later
//
// The SubDL account of the process (see remote::SiteAccount). Its figure is the
// number of downloads left today.

#pragma once

#include "services/subdl/subdl_client.h"
#include "services/subdl/subdl_store.h"
#include "services/remote/site_account.h"

namespace niratan::subdl {

using Account = remote::SiteAccount<Store, Client>;

}  // namespace niratan::subdl

extern template class niratan::remote::SiteAccount<niratan::subdl::Store, niratan::subdl::Client>;
