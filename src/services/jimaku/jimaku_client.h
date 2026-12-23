// SPDX-License-Identifier: GPL-3.0-or-later
//
// Jimaku's web API, with the account's API key (see remote::SiteClient). The
// titles a user searches for are the only thing sent about them.
//
// Jimaku allows an address 25 requests a minute and says in each reply how many
// are left. The process has one client (see Account).
//
// The key goes to the API alone. A file is asked for without it, and with it
// only once the site has refused; an address on another host is never asked.

#pragma once

#include <QObject>
#include <QString>

#include <optional>

#include "services/jimaku/jimaku_models.h"
#include "services/jimaku/jimaku_store.h"
#include "services/remote/site_client.h"

namespace niratan::jimaku {

using remote::Answer;
using remote::Callback;
using remote::Failure;
using remote::Patience;

class Client : public remote::SiteClient {
    Q_OBJECT

   public:
    static QString default_url();
    // Where a user makes an API key, and the page a browser shows of an entry.
    static QString account_url();
    static QString page_url(int entry);

    Client(const QString& site, Store store, QObject* parent = nullptr);

    // Asks whether the site takes this key, which need not be the stored one.
    // The value says nothing.
    void check_key(const QString& api_key, QObject* context, Callback<int> callback);
    // The entries, anime and others, of the first title in searches_for(title)
    // that has any; an empty list when none does.
    void find(const QString& title, QObject* context, Callback<QList<Entry>> callback);
    void entry(int id, QObject* context, Callback<Entry> callback);
    // With an episode, the files the site takes for it. It also knows ranges
    // and sequels numbered on from the season before.
    void files(int entry, std::optional<int> episode, QObject* context,
               Callback<QList<RemoteFile>> callback, Patience patience = Patience::brief);
    void download(const RemoteFile& file, QObject* context, Callback<QByteArray> callback,
                  Patience patience = Patience::brief);

   private:
    void find_next(QList<Search> searches, QList<Entry> found, QObject* context,
                   Callback<QList<Entry>> callback);
    Failure failure_of(const QNetworkReply& reply, const QByteArray& body) const override;
    // Asks with the key for a file that is refused without it.
    std::optional<Download> follow_up(const Download& download, const QNetworkReply& reply,
                                      Failure failure) const override;
    QNetworkRequest::RedirectPolicy download_redirects() const override {
        return QNetworkRequest::SameOriginRedirectPolicy;
    }
    QByteArray key() const;

    Store store_;
};

}  // namespace niratan::jimaku
