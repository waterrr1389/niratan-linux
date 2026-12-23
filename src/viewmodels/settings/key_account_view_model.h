// SPDX-License-Identifier: GPL-3.0-or-later
//
// The state and commands of an account opened with an API key, for the
// settings page of its site.

#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

#include <functional>
#include <memory>

#include "services/remote/key_account.h"

namespace niratan::viewmodels {

class KeyAccountViewModel : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    // A key is stored and the site has not refused it. A refused key stays
    // stored until another one replaces it.
    Q_PROPERTY(bool connected READ connected NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)

   public:
    // What to tell the user about a failure; empty for none.
    using FailureText = std::function<QString(remote::Failure)>;

    bool connected() const { return account_->connected(); }
    bool busy() const { return account_->busy(); }
    QString error() const;

    // Called once when the page opens; see remote::KeyAccount::refresh.
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void connectAccount(const QString& api_key);
    Q_INVOKABLE void disconnectAccount();

   signals:
    void changed();

   protected:
    KeyAccountViewModel(std::shared_ptr<remote::KeyAccount> account, FailureText failure_text,
                        QObject* parent);

    const remote::KeyAccount& account() const { return *account_; }

   private:
    std::shared_ptr<remote::KeyAccount> account_;
    FailureText failure_text_;
};

}  // namespace niratan::viewmodels
