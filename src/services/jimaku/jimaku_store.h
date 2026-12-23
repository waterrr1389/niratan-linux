// SPDX-License-Identifier: GPL-3.0-or-later
//
// What Niratan keeps for Jimaku:
//   <data root>/jimaku.json          the API key (see remote::KeyFile)
//   <data root>/jimaku_titles.json   the entry the user confirmed for a title
//                                    guessed from a file name: {title: {"id": int,
//                                    "release": string}}, the release being that
//                                    of the file downloaded last
// An empty data root keeps nothing.

#pragma once

#include <QString>

#include <filesystem>
#include <optional>

#include "services/remote/site_store.h"

namespace niratan::jimaku {

struct Remembered {
    int entry = 0;
    // See subtitles::FileFacts.
    QString release;

    bool operator==(const Remembered&) const = default;
};

class Store : public remote::SiteStore {
   public:
    static Store at_data_root();

    explicit Store(const std::filesystem::path& data_root);

    std::optional<Remembered> remembered(const QString& title) const;
    void remember(const QString& title, const Remembered& remembered);
};

}  // namespace niratan::jimaku
