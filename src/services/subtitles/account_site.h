// SPDX-License-Identifier: GPL-3.0-or-later
//
// What Jimaku and SubDL have in common as a Site: an account (see
// remote::SiteAccount) that holds the key, the data root and the client.

#pragma once

#include <memory>

#include "services/subtitles/subtitle_site.h"

namespace niratan::subtitles {

template <typename Account> class AccountSite : public Site {
   public:
    AccountSite() : account_(Account::shared()) {
        connect(&account_->client(), &remote::SiteClient::waitingChanged, this,
                &Site::waitingChanged);
    }

    bool has_key() const final { return !account_->store().key_file().key().isEmpty(); }
    const std::filesystem::path& data_root() const final { return account_->store().data_root(); }
    bool waiting() const final { return account_->client().waiting(); }

   protected:
    Account& account() const { return *account_; }

   private:
    std::shared_ptr<Account> account_;
};

}  // namespace niratan::subtitles
