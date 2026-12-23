// SPDX-License-Identifier: GPL-3.0-or-later
//
// SubDL's web API, version 2, with the account's API key (see
// remote::SiteClient). A video's file name without its folders and the titles a
// user searches for are the only things sent about them.
//
// A free account has 2000 searches and 50 downloads a day. When a day's share
// is used up a request ends in quota_used_up at once, since waiting does not
// help. The process has one client (see Account).
//
// The key goes to the API's own host alone. A download that leads to another
// host is fetched there without it.

#pragma once

#include <QObject>
#include <QString>

#include <optional>

#include "services/remote/site_client.h"
#include "services/subdl/subdl_models.h"
#include "services/subdl/subdl_store.h"

namespace niratan::subdl {

using remote::Answer;
using remote::Callback;
using remote::Failure;
using remote::Patience;

struct Listing {
    // SubDL's id of the work, as it gave it.
    QString entry;
    bool movie = false;
    std::optional<int> season = {};
    std::optional<int> episode = {};
    bool packs_only = false;
    // Each costs a search.
    int most_pages = 1;
};

class Client : public remote::SiteClient {
    Q_OBJECT

   public:
    static QString default_url();
    // Where a user makes an API key.
    static QString account_url();

    Client(const QString& site, Store store, QObject* parent = nullptr);

    // Asks whether the site takes this key, which need not be the stored one.
    // The value is the number of downloads left today, or -1. Costs nothing.
    void check_key(const QString& api_key, QObject* context, Callback<int> callback);
    void find_by_file_name(const QString& file_name, QObject* context,
                           Callback<QList<subtitles::Entry>> callback);
    void find_by_title(const QString& title, QObject* context,
                       Callback<QList<subtitles::Entry>> callback);
    // Which form of a work's id SubDL takes here is not documented. Until one has
    // brought a list, an answer that may be due to the form is asked for in the
    // other one too, which costs a search. When neither is understood that is a
    // failure, not an empty list.
    void files(const Listing& listing, QObject* context,
               Callback<QList<subtitles::SiteFile>> callback, Patience patience = Patience::brief);
    // The zip archive of a subtitle.
    void download(const QString& address, QObject* context, Callback<QByteArray> callback,
                  Patience patience = Patience::brief);

   private:
    void find(const QString& path, const QUrlQuery& query, QObject* context,
              Callback<QList<subtitles::Entry>> callback);
    // Ends in not_found when SubDL refuses the first page.
    void files_from(const Listing& listing, int page, QList<subtitles::SiteFile> found,
                    QObject* context, Callback<QList<subtitles::SiteFile>> callback,
                    Patience patience);
    Failure failure_of(const QNetworkReply& reply, const QByteArray& body) const override;
    // Follows a redirect, to another host without the key.
    std::optional<Download> follow_up(const Download& download, const QNetworkReply& reply,
                                      Failure failure) const override;
    QNetworkRequest::RedirectPolicy download_redirects() const override {
        return QNetworkRequest::ManualRedirectPolicy;
    }
    static QByteArray authorization(const QString& api_key);
    QByteArray authorization() const { return authorization(store_.key_file().key()); }

    Store store_;
    // "sd12" rather than 12; unknown until SubDL has listed files for one.
    std::optional<bool> prefixed_ids_;
};

}  // namespace niratan::subdl
