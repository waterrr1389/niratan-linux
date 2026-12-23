// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Jiten page of Settings: the process's account (jiten::Account), which
// goes on checking a key after the page has gone. A stored key is never handed
// back to the page.

#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

#include <memory>

#include "services/jiten/jiten_account.h"

namespace niratan::viewmodels {

// What to tell the user about a failure; empty for none.
QString jiten_failure_text(jiten::Failure failure);

class JitenAccountViewModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    // A key is stored and Jiten has not refused it. A refused key stays stored
    // until another one replaces it.
    Q_PROPERTY(bool connected READ connected NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    // The number of words Jiten counts as known or being learned, -1 until it
    // has answered.
    Q_PROPERTY(int knownWords READ known_words NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)

   public:
    explicit JitenAccountViewModel(QObject* parent = nullptr);

    bool connected() const { return account_->connected(); }
    bool busy() const { return account_->busy(); }
    int known_words() const { return account_->known_words(); }
    QString error() const;

    // Called once when the page opens; see jiten::Account::refresh.
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void connectAccount(const QString& api_key);
    Q_INVOKABLE void disconnectAccount();

   signals:
    void changed();

   private:
    std::shared_ptr<jiten::Account> account_;
};

}  // namespace niratan::viewmodels
