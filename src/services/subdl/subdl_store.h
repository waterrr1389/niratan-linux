// SPDX-License-Identifier: GPL-3.0-or-later
//
// What Niratan keeps for SubDL:
//   <data root>/subdl.json          the API key (see remote::KeyFile)
//   <data root>/subdl_titles.json   the work the user confirmed for a title
//                                   guessed from a file name, as SubDL listed
//                                   it, with the release of the file downloaded
//                                   last (see remote::TitleFile)
// An empty data root keeps nothing.

#pragma once

#include <QString>

#include <filesystem>
#include <optional>

#include "services/remote/site_store.h"
#include "services/subtitles/subtitle_site.h"

namespace niratan::subdl {

class Store : public remote::SiteStore {
   public:
    static Store at_data_root();

    explicit Store(const std::filesystem::path& data_root);

    std::optional<subtitles::Remembered> remembered(const QString& title) const;
    void remember(const QString& title, const subtitles::Remembered& remembered);
};

}  // namespace niratan::subdl
