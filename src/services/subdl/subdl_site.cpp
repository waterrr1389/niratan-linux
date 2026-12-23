// SPDX-License-Identifier: GPL-3.0-or-later

#include "subdl_site.h"

#include <QCoreApplication>
#include <QTimer>

#include <algorithm>
#include <utility>

#include "services/subdl/subdl_account.h"
#include "services/subtitles/account_site.h"
#include "services/subtitles/english_names.h"
#include "services/subtitles/subtitle_archive.h"

namespace niratan::subdl {
namespace {

using Kind = subtitles::Entry::Kind;
using subtitles::FileKind;

constexpr int kEpisodePages = 2;
constexpr int kSeasonPages = 3;

// Adds the entries `known` lacks.
void add_new(QList<subtitles::Entry>& known, const QList<subtitles::Entry>& more) {
    for (const auto& entry : more) {
        if (std::ranges::none_of(known, [&entry](const auto& other) {
                return entry_number(other.id) == entry_number(entry.id);
            })) {
            known.append(entry);
        }
    }
}

// What SubDL reads in the file name differs from what Niratan does.
bool read_otherwise(const subtitles::Entry& entry, const subtitles::Wanted& wanted) {
    return (entry.season && entry.season != wanted.season.value_or(1)) ||
        (entry.episode && entry.episode != wanted.episode);
}

// The subtitle in a download that should hold one. Several are handed on as a
// pack, and so is what is no zip archive, whose opening then fails.
subtitles::Downloaded only_file(const subtitles::SiteFile& file, const QByteArray& bytes) {
    auto archive = subtitles::SubtitleArchive::open(bytes);
    if (archive && archive->names().size() == 1) {
        if (auto text = archive->read(0)) {
            return {.name = archive->names().first(), .bytes = std::move(*text)};
        }
    }
    return {.name = file.name, .bytes = bytes, .pack = true};
}

class SubdlSite : public subtitles::AccountSite<Account> {
   public:
    QString name() const override { return QStringLiteral("SubDL"); }
    QString language() const override { return QStringLiteral("en"); }
    bool by_season() const override { return true; }

    subtitles::VideoName read_video(const QString& path) const override {
        const auto video = subtitles::english_video(path);
        const int season = video.wanted.season.value_or(1);
        return {.title = video.title,
                .label = season == 1 || video.title.isEmpty()
                    ? video.title
                    : QCoreApplication::translate("Subtitles", "%1 Season %2")
                          .arg(video.title)
                          .arg(season),
                // A folder's name is the user's own affair until they send it.
                .may_search = video.titled_itself,
                .wanted = video.wanted};
    }

    void know_entry(subtitles::Wanted& wanted, const subtitles::Entry& entry) const override {
        subtitles::know_english_entry(wanted,
                                      {.names = QStringList{entry.name} + entry.other_names,
                                       .year = entry.year,
                                       .movie = entry.kind == Kind::unknown
                                           ? std::nullopt
                                           : std::optional(entry.kind == Kind::film),
                                       .shared_title = entry.shared_title});
    }

    std::optional<subtitles::Remembered> remembered(const QString& title) const override {
        return account().store().remembered(title);
    }

    void remember(const QString& title, const subtitles::Remembered& remembered) override {
        account().store().remember(title, remembered);
    }

    QList<subtitles::SeasonFile> read_pack(const subtitles::SiteFile& pack,
                                           const QStringList& names) const override {
        const QString release = pack.name.left(pack.name.lastIndexOf(u'.'));
        const subtitles::SiteClaims claims{.language = pack.facts.languages.value(0),
                                           .season = {},
                                           .episode = {},
                                           .hearing_impaired = pack.facts.lesser == 1};
        QList<subtitles::SeasonFile> files;
        for (const auto& name : names) {
            files.append({.name = name,
                          .pack = pack.name,
                          .facts = subtitles::english_pack_facts(release, name, claims),
                          .release = pack.name});
        }
        return files;
    }

    void find(const subtitles::Search& search, QObject* context,
              Callback<subtitles::Found> callback) override {
        const auto by_title = [this, search, context, callback](QList<subtitles::Entry> known) {
            account().client().find_by_title(
                search.title, context,
                [search, known = std::move(known),
                 callback](const Answer<QList<subtitles::Entry>>& answer) {
                    if (!answer.value) {
                        callback({.value = std::nullopt, .failure = answer.failure});
                        return;
                    }
                    subtitles::Found found{.entries = known, .certain = {}};
                    add_new(found.entries, *answer.value);
                    mark_shared_titles(found.entries);
                    // What SubDL takes the file name for must be the same work and
                    // episode.
                    const auto named = entry_named(found.entries, search.title, search.year);
                    if (known.isEmpty() ||
                        (named == 0 && !read_otherwise(known.first(), search.wanted))) {
                        found.certain = named;
                    }
                    callback({.value = std::move(found), .failure = Failure::none});
                });
        };
        if (search.file_name.isEmpty()) {
            by_title({});
            return;
        }
        account().client().find_by_file_name(
            search.file_name, context,
            [by_title, callback](const Answer<QList<subtitles::Entry>>& answer) {
                // A name SubDL cannot read leaves the title to go by. The rest
                // would end the second search as well.
                const bool ends = answer.failure == Failure::unauthorized ||
                    answer.failure == Failure::quota_used_up ||
                    answer.failure == Failure::rate_limited;
                if (ends) {
                    callback({.value = std::nullopt, .failure = answer.failure});
                } else {
                    by_title(answer.value.value_or(QList<subtitles::Entry>()));
                }
            });
    }

    void reopen(const subtitles::Entry& entry, QObject* context,
                Callback<subtitles::Entry> callback) override {
        // SubDL has no way to ask for one work; its files tell whether it is there.
        QTimer::singleShot(0, context, [entry, callback = std::move(callback)] {
            callback({.value = entry, .failure = Failure::none});
        });
    }

    void files(const subtitles::Entry& entry, const subtitles::Scope& scope, QObject* context,
               Callback<QList<subtitles::SiteFile>> callback, Patience patience) override {
        Listing listing{.entry = entry.id,
                        .movie = entry.kind == Kind::film,
                        .season = scope.season,
                        .episode = scope.episode,
                        .packs_only = false,
                        .most_pages = scope.episode ? kEpisodePages : kSeasonPages};
        if (listing.movie || scope.only_episode) {
            if (listing.movie) {
                listing.season.reset();
                listing.episode.reset();
            }
            account().client().files(listing, context, std::move(callback), patience);
            return;
        }
        // Packs may lie far down the list, and are asked for first since one of
        // them can serve the whole season with a single download.
        Listing packs = listing;
        packs.episode.reset();
        packs.packs_only = true;
        packs.most_pages = 1;
        account().client().files(
            packs, context,
            [this, listing, context, callback, patience](Answer<QList<subtitles::SiteFile>> first) {
                if (!first.value) {
                    callback(std::move(first));
                    return;
                }
                account().client().files(
                    listing, context,
                    [found = std::move(*first.value),
                     callback](Answer<QList<subtitles::SiteFile>> second) {
                        if (second.value) {
                            for (const auto& file : found) {
                                if (std::ranges::find(*second.value, file.address,
                                                      &subtitles::SiteFile::address) ==
                                    second.value->end()) {
                                    second.value->append(file);
                                }
                            }
                        }
                        callback(std::move(second));
                    },
                    patience);
            },
            patience);
    }

    void download(const subtitles::SiteFile& file, QObject* context,
                  Callback<subtitles::Downloaded> callback, Patience patience) override {
        account().client().download(
            file.address, context,
            [file, callback = std::move(callback)](const Answer<QByteArray>& answer) {
                if (!answer.value) {
                    callback({.value = std::nullopt, .failure = answer.failure});
                } else if (file.kind == FileKind::text) {
                    callback({.value = only_file(file, *answer.value), .failure = Failure::none});
                } else {
                    callback({.value = subtitles::Downloaded{file.name, *answer.value, true},
                              .failure = Failure::none});
                }
            },
            patience);
    }
};

}  // namespace

std::unique_ptr<subtitles::Site> make_site() {
    return std::make_unique<SubdlSite>();
}

}  // namespace niratan::subdl
