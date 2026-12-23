// SPDX-License-Identifier: GPL-3.0-or-later

#include "season_plan.h"

#include <QCollator>
#include <QMap>
#include <QSet>

#include <algorithm>
#include <tuple>

namespace niratan::subtitles {
namespace {

using Why = PlannedFile::Why;

// Of the right kind and season, for one episode, and not only in another
// language: a file a user may choose for some video of the season.
bool usable(const SeasonFile& file, const Wanted& video, const QString& language) {
    return file.facts.extra == video.extra && !of_another_season(file.facts, video) &&
        language_fit(file.facts, language) != LanguageFit::another;
}

bool names_episode(const SeasonFile& file, const Wanted& video) {
    return video.episode && file.facts.episodes && file.facts.episodes->single() &&
        file.facts.episodes->first == *video.episode;
}

bool same_episode(const Wanted& left, const Wanted& right) {
    return left.episode && left.episode == right.episode && left.extra == right.extra &&
        left.season.value_or(1) == right.season.value_or(1);
}

bool fits_release(const SeasonFile& file, const Wanted& video) {
    return video.release.isEmpty() || file.facts.release == video.release;
}

class Planner {
   public:
    Planner(const QList<Wanted>& videos, const QList<SeasonFile>& files, const QString& language)
        : videos_(videos), files_(files), language_(language) {
        for (const auto& file : files) {
            if (may_begin(file)) {
                const int first = file.facts.episodes->first;
                const QString count = numbering_of(file, file.release);
                lowest_[count] = std::min(lowest_.value(count, first), first);
            }
        }
        for (const auto& video : videos) {
            QList<qsizetype> found;
            for (qsizetype index = 0; index < files.size(); ++index) {
                if (names_episode(files.at(index), video) &&
                    usable(files.at(index), video, language)) {
                    found.append(index);
                }
            }
            candidates_.append(found);
        }
    }

    bool certain(qsizetype index, qsizetype video) const {
        const SeasonFile& file = files_.at(index);
        const Wanted& wanted = videos_.at(video);
        if (!certain_for(file.facts, wanted, lowest_.value(numbering_of(file, file.release), 1))) {
            return false;
        }
        // Folders of one pack that all have the episode are other seasons or
        // releases; only a stated season tells which.
        QSet<QString> folders;
        QSet<QString> of_season;
        for (const auto& candidate : files_) {
            if (file.pack.isEmpty() || candidate.pack != file.pack ||
                candidate.facts.extra != wanted.extra || !names_episode(candidate, wanted)) {
                continue;
            }
            folders.insert(candidate.facts.folder);
            if (wanted.season && candidate.facts.season == wanted.season) {
                of_season.insert(candidate.facts.folder);
            }
        }
        return folders.size() <= 1 || of_season == QSet{file.facts.folder};
    }

    // Those that serve more videos for certain first, then those that serve
    // more at all, then those with fewer files to pass over, then those made for
    // the videos' own release.
    QStringList releases() const {
        QMap<QString, std::tuple<int, int, int, int>> serves;
        for (qsizetype video = 0; video < videos_.size(); ++video) {
            QMap<QString, bool> found;
            for (const auto index : candidates_.at(video)) {
                bool& sure = found[files_.at(index).release];
                sure = sure || certain(index, video);
            }
            for (const auto& [release, sure] : found.asKeyValueRange()) {
                auto& [certain, all, lesser, foreign] = serves[release];
                certain -= sure ? 1 : 0;
                all -= 1;
            }
            for (const auto index : candidates_.at(video)) {
                const SeasonFile& file = files_.at(index);
                auto& [certain, all, lesser, foreign] = serves[file.release];
                lesser += file.facts.lesser > 0 ? 1 : 0;
                foreign += fits_release(file, videos_.at(video)) ? 0 : 1;
            }
        }
        QStringList result = serves.keys();
        std::ranges::stable_sort(result, {}, [&serves](const auto& name) { return serves[name]; });
        return result;
    }

    // The video's best file: from the chosen release, else a certain one, else
    // any, each in the order of `releases`.
    std::optional<qsizetype> best(qsizetype video, const QStringList& releases,
                                  const std::optional<QString>& chosen) const {
        QCollator collator;
        collator.setNumericMode(true);
        std::optional<qsizetype> found;
        const auto rank = [&](qsizetype index) {
            const SeasonFile& file = files_.at(index);
            return std::tuple(chosen && file.release != *chosen, !certain(index, video),
                              file.facts.lesser, language_fit(file.facts, language_),
                              releases.indexOf(file.release));
        };
        for (const auto index : candidates_.at(video)) {
            if (!found || rank(index) < rank(*found) ||
                (rank(index) == rank(*found) &&
                 collator.compare(files_.at(index).name, files_.at(*found).name) < 0)) {
                found = index;
            }
        }
        return found;
    }

    Why why_none(const Wanted& video) const {
        if (!video.episode) {
            return Why::no_episode;
        }
        const bool elsewhere = std::ranges::any_of(files_, [&](const SeasonFile& file) {
            return names_episode(file, video) && file.facts.extra == video.extra &&
                !of_another_season(file.facts, video);
        });
        return elsewhere ? Why::other_language : Why::no_file;
    }

   private:
    const QList<Wanted>& videos_;
    const QList<SeasonFile>& files_;
    const QString& language_;
    QHash<QString, int> lowest_;
    // For each video, the files that name its episode.
    QList<QList<qsizetype>> candidates_;
};

}  // namespace

SeasonPlan plan_season(const QList<Wanted>& videos, const QList<SeasonFile>& files,
                       const QHash<int, QList<qsizetype>>& told, const QString& language,
                       const std::optional<QString>& release) {
    const Planner planner(videos, files, language);
    SeasonPlan plan;
    plan.releases = planner.releases();
    const auto chosen =
        release && plan.releases.contains(*release) ? release : std::optional<QString>();
    plan.release = chosen.value_or(plan.releases.value(0));

    QSet<qsizetype> taken;
    for (qsizetype index = 0; index < videos.size(); ++index) {
        const Wanted& video = videos.at(index);
        PlannedFile planned;
        planned.shared = std::ranges::count_if(videos, [&video](const Wanted& other) {
                             return same_episode(video, other);
                         }) > 1;
        planned.file = planner.best(index, plan.releases, chosen);
        if (planned.file) {
            planned.why = Why::found;
            planned.certain = !planned.shared && planner.certain(*planned.file, index);
            planned.other_release = files.at(*planned.file).release != plan.release;
            taken.insert(*planned.file);
        } else {
            planned.why = planner.why_none(video);
        }
        plan.videos.append(planned);
    }
    // Two videos whose names lead to one file cannot both be right.
    QHash<qsizetype, int> given;
    for (const auto& planned : plan.videos) {
        if (planned.file) {
            ++given[*planned.file];
        }
    }
    for (auto& planned : plan.videos) {
        planned.certain = planned.certain && given.value(*planned.file) == 1;
    }
    // What a site says of a file gives way to what the names say, and to what it
    // said of the file before.
    for (qsizetype index = 0; index < videos.size(); ++index) {
        const Wanted& video = videos.at(index);
        PlannedFile& planned = plan.videos[index];
        if (planned.file || !video.episode || !video.extra.isEmpty() || planned.shared) {
            continue;
        }
        auto files_told = told.value(*video.episode);
        files_told.removeIf([&](qsizetype file) {
            return taken.contains(file) || !usable(files.at(file), video, language);
        });
        if (files_told.isEmpty()) {
            continue;
        }
        const auto best = *std::ranges::min_element(files_told, {}, [&](qsizetype file) {
            return std::pair(chosen && files.at(file).release != *chosen,
                             language_fit(files.at(file).facts, language));
        });
        planned = {.why = Why::found,
                   .file = best,
                   .certain = false,
                   .other_release = false,
                   .told = true,
                   .shared = false};
        taken.insert(best);
    }
    return plan;
}

}  // namespace niratan::subtitles
