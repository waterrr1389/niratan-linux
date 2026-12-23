// SPDX-License-Identifier: GPL-3.0-or-later
//
// An account on a site that is opened with an API key: the stored key and the
// last check of one. A key is stored only once the site has accepted it. A newer
// connect or disconnect drops the answer to an older one.

#pragma once

#include <QObject>
#include <QString>

#include <functional>

#include "services/remote/remote_answer.h"

namespace niratan::remote {

class KeyAccount : public QObject {
    Q_OBJECT

   public:
    enum class StoreFailure { none, not_saved, not_removed };

    // A key is stored and the site has not refused it. A refused key stays
    // stored until another one replaces it.
    bool connected() const { return connected_; }
    bool busy() const { return busy_; }
    // What the site said about the account, -1 until it has answered.
    int figure() const { return figure_; }
    Failure failure() const { return failure_; }
    StoreFailure store_failure() const { return store_failure_; }

    // For a page that opens: asks for the stored key's account. A running
    // check goes on instead, and the first page after a failed connect_key()
    // finds that failure.
    void refresh();
    void connect_key(const QString& api_key);
    void disconnect_key();

   signals:
    void changed();

   protected:
    using Checked = std::function<void(Answer<int>)>;

    explicit KeyAccount(bool key_stored) : connected_(key_stored) {}

    virtual QString stored_key() const = 0;
    virtual bool save_key(const QString& api_key) = 0;
    virtual bool clear_key() = 0;
    // Asks the site about the key and hands on its figure.
    virtual void ask(const QString& api_key, Checked checked) = 0;

   private:
    void check(const QString& api_key, bool save);

    bool connected_ = false;
    bool busy_ = false;
    bool connect_failed_ = false;
    int figure_ = -1;
    Failure failure_ = Failure::none;
    StoreFailure store_failure_ = StoreFailure::none;
    // Drops an answer about a key that was replaced or removed meanwhile.
    quint64 generation_ = 0;
};

}  // namespace niratan::remote
