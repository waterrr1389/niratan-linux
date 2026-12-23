// SPDX-License-Identifier: GPL-3.0-or-later

#include "subdl_store.h"

#include <QJsonArray>
#include <QJsonObject>

#include "services/storage/app_roots.h"

namespace niratan::subdl {

using Kind = subtitles::Entry::Kind;

Store Store::at_data_root() {
    return Store(storage::data_root());
}

Store::Store(const std::filesystem::path& data_root) : SiteStore(data_root, "subdl") {}

std::optional<subtitles::Remembered> Store::remembered(const QString& title) const {
    const QJsonObject saved = choice(title);
    subtitles::Remembered result;
    result.entry.id = saved.value("id").toString();
    result.entry.name = saved.value("name").toString();
    result.entry.other_names = saved.value("otherNames").toVariant().toStringList();
    result.entry.year = saved.value("year").toString();
    result.entry.page_url = saved.value("page").toString();
    const QString type = saved.value("type").toString();
    result.entry.kind = type == u"movie" ? Kind::film
        : type == u"tv"                  ? Kind::series
                                         : Kind::unknown;
    // Without a word on it the title may be another work's as well.
    result.entry.shared_title = saved.value("sharedTitle").toBool(true);
    result.release = saved.value("release").toString();
    return result.entry.id.isEmpty() || result.entry.name.isEmpty() ? std::nullopt
                                                                    : std::optional(result);
}

void Store::remember(const QString& title, const subtitles::Remembered& remembered) {
    const auto& entry = remembered.entry;
    set_choice(title,
               {{"id", entry.id},
                {"name", entry.name},
                {"otherNames", QJsonArray::fromStringList(entry.other_names)},
                {"year", entry.year},
                {"page", entry.page_url},
                {"type",
                 entry.kind == Kind::film         ? QStringLiteral("movie")
                     : entry.kind == Kind::series ? QStringLiteral("tv")
                                                  : QString()},
                {"sharedTitle", entry.shared_title},
                {"release", remembered.release}});
}

}  // namespace niratan::subdl
