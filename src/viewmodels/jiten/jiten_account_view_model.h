// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Jiten account for its settings page (see services/jiten/jiten_account.h).

#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

#include <memory>

#include "services/jiten/jiten_account.h"
#include "viewmodels/settings/key_account_view_model.h"

namespace niratan::viewmodels {

// What to tell the user about a failure; empty for none.
QString jiten_failure_text(jiten::Failure failure);

class JitenAccountViewModel : public KeyAccountViewModel {
    Q_OBJECT
    QML_ELEMENT
    // The number of words Jiten counts as known or being learned, -1 until it
    // has answered.
    Q_PROPERTY(int knownWords READ known_words NOTIFY changed)

   public:
    explicit JitenAccountViewModel(QObject* parent = nullptr);

    int known_words() const { return account_->known_words(); }

   private:
    explicit JitenAccountViewModel(std::shared_ptr<jiten::Account> account, QObject* parent);

    std::shared_ptr<jiten::Account> account_;
};

}  // namespace niratan::viewmodels
