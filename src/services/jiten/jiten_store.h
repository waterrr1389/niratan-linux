// SPDX-License-Identifier: GPL-3.0-or-later
//
// What Niratan keeps for jiten.moe:
//   <data root>/jiten.json           {"apiKey": string}, readable by the owner
//                                    only, as the key opens the whole account
//   <data root>/jiten_titles.json    the work shown for a guessed title,
//                                    matched or chosen by the user:
//                                    {title: {"id": int, "name": string}}
//   <cache root>/jiten/<name>.json   saved replies: {"savedAt": seconds since
//                                    the Unix epoch, "reply": object}
// A missing or damaged file reads as empty. An empty root, as when there is no
// home directory, keeps nothing.

#pragma once

#include <QDateTime>
#include <QJsonDocument>
#include <QString>

#include <filesystem>
#include <optional>

namespace niratan::jiten {

struct SavedReply {
    QDateTime saved_at;
    QJsonDocument reply;
};

class Store {
   public:
    static Store at_app_roots();

    Store(std::filesystem::path data_root, std::filesystem::path cache_root);

    // Empty when none is stored.
    QString api_key() const;
    // Another key may belong to another account, so saving or clearing one
    // drops the saved replies.
    bool save_api_key(const QString& key);
    bool clear_api_key();

    std::optional<int> remembered_title(const QString& guessed) const;
    void remember_title(const QString& guessed, int id, const QString& name);

    std::optional<SavedReply> reply(const QString& name) const;
    void save_reply(const QString& name, const QJsonDocument& reply);

   private:
    void drop_replies();
    std::filesystem::path key_file() const;
    std::filesystem::path titles_file() const;
    std::filesystem::path replies() const;

    std::filesystem::path data_root_;
    std::filesystem::path cache_root_;
};

}  // namespace niratan::jiten
