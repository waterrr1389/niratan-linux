// SPDX-License-Identifier: GPL-3.0-or-later
//
// What is kept for a site whose name is `name`:
//   <data root>/<name>.json          the API key (see KeyFile)
//   <data root>/<name>_titles.json   what the user chose for the titles guessed
//                                    from file names: {title: {...}}
// An empty data root keeps nothing. Losing a choice costs only making it again,
// so a failed write of one is not reported.

#pragma once

#include <QJsonObject>
#include <QString>

#include <filesystem>
#include <string>

#include "services/remote/key_file.h"

namespace niratan::remote {

class SiteStore {
   public:
    const std::filesystem::path& data_root() const { return data_root_; }

    KeyFile& key_file() { return key_file_; }
    const KeyFile& key_file() const { return key_file_; }

   protected:
    SiteStore(std::filesystem::path data_root, const std::string& name);

    // Empty when nothing is kept for the title.
    QJsonObject choice(const QString& title) const;
    void set_choice(const QString& title, const QJsonObject& choice);

   private:
    std::filesystem::path data_root_;
    std::filesystem::path titles_file_;
    KeyFile key_file_;
};

}  // namespace niratan::remote
