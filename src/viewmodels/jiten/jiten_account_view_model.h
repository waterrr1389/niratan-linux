// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Jiten page of Settings: the account's API key. A key is stored
// only once Jiten has accepted it, and is never handed back to the page.

#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

#include "services/jiten/jiten_client.h"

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
    explicit JitenAccountViewModel(QObject* parent = nullptr,
                                   const QString& base_url = jiten::Client::default_url());

    bool connected() const { return connected_; }
    bool busy() const { return busy_; }
    int known_words() const { return known_words_; }
    QString error() const { return error_; }

    // Asks Jiten for the stored key's account.
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void connectAccount(const QString& api_key);
    Q_INVOKABLE void disconnectAccount();

   signals:
    void changed();

   private:
    void check(const QString& api_key, bool save);

    jiten::Store store_;
    jiten::Client client_;
    bool connected_ = false;
    bool busy_ = false;
    int known_words_ = -1;
    QString error_;
    // Drops an answer about a key that was replaced or removed meanwhile.
    quint64 generation_ = 0;
};

}  // namespace niratan::viewmodels
