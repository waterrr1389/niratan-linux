// SPDX-License-Identifier: GPL-3.0-or-later

#include "subtitle_season_view_model.h"

#include <QCollator>
#include <QFileInfo>
#include <QTimer>

#include <algorithm>
#include <utility>

#include "services/player/playback_history.h"
#include "services/player/video_settings.h"
#include "services/subtitles/existing_subtitle.h"
#include "subtitle_texts.h"

namespace niratan::viewmodels {

using remote::Answer;
using remote::Failure;
using remote::Patience;
using subtitles::FileKind;
using subtitles::SiteFile;
using State = subtitles::JobResult::State;
using Why = subtitles::PlannedFile::Why;

namespace {

// Each is held in memory while the panel is open.
constexpr int kMostPacks = 3;

}  // namespace

SubtitleSeasonViewModel::SubtitleSeasonViewModel(QObject* parent) : SubtitleTitleViewModel(parent) {
    for (const auto& site : all_sites()) {
        connect(site.get(), &subtitles::Site::waitingChanged, this,
                &SubtitleSeasonViewModel::activityChanged);
    }
}

// The requests end after this object's own part is gone, and the client tells of
// each that it held back.
SubtitleSeasonViewModel::~SubtitleSeasonViewModel() {
    for (const auto& site : all_sites()) {
        site->disconnect(this);
    }
}

QStringList SubtitleSeasonViewModel::seasons() const {
    QStringList titles;
    for (const auto& season : seasons_) {
        const QString title = season.name.label.isEmpty() ? tr("Unknown Title") : season.name.label;
        const QString& year = season.name.wanted.year;
        titles.append(year.isEmpty() ? title : title + QStringLiteral(" (%1)").arg(year));
    }
    return titles;
}

const QList<SubtitleSeasonViewModel::Video>& SubtitleSeasonViewModel::videos() const {
    static const QList<Video> none;
    return seasons_.isEmpty() ? none : seasons_.at(season_).videos;
}

void SubtitleSeasonViewModel::open(const QStringList& paths) {
    close();
    paths_ = paths;
    use_profile_site();
    open_again();
}

void SubtitleSeasonViewModel::open_again() {
    seasons_.clear();
    season_ = 0;
    if (paths_.isEmpty()) {
        return;
    }
    const auto states = player::PlaybackHistory::at_data_root().states_for(
        QSet<QString>(paths_.begin(), paths_.end()));
    for (const auto& path : std::as_const(paths_)) {
        const auto name = site().read_video(path);
        auto season = std::ranges::find_if(seasons_, [&name](const Season& known) {
            return known.name.label.compare(name.label, Qt::CaseInsensitive) == 0 &&
                known.name.wanted.year == name.wanted.year;
        });
        if (season == seasons_.end()) {
            season = seasons_.insert(seasons_.end(), Season{.name = name, .videos = {}});
        }
        season->videos.append({.path = path,
                               .wanted = name.wanted,
                               .duration = states.value(path).duration.value_or(0),
                               .existing = {},
                               .missing = !QFileInfo(path).isFile()});
    }
    QCollator collator;
    collator.setNumericMode(true);
    for (auto& season : seasons_) {
        std::ranges::stable_sort(season.videos, [&collator](const Video& left, const Video& right) {
            return collator.compare(left.path, right.path) < 0;
        });
    }
    chooseSeason(0);
}

void SubtitleSeasonViewModel::close() {
    cancel();
    end_requests();
    run_.reset();
    run_videos_.clear();
    stopped_ = false;
    paths_.clear();
    open_again();
    entry_replaced();
    forget_title();
    plan();
    emit progressChanged();
}

void SubtitleSeasonViewModel::chooseSeason(int index) {
    if (index < 0 || index >= seasons_.size() || run_) {
        return;
    }
    end_requests();
    forget_title();
    season_ = index;
    entry_replaced();
    look_for_existing();
    find_title(videos().first().path, seasons_.at(index).name);
}

void SubtitleSeasonViewModel::look_for_existing() {
    if (seasons_.isEmpty()) {
        return;
    }
    subtitles::SidecarFolders folders;
    for (auto& video : seasons_[season_].videos) {
        video.existing = subtitles::existing_subtitle(
            video.path, site().language(),
            subtitles::subtitle_folders(video.path, site().data_root()), folders);
    }
}

void SubtitleSeasonViewModel::entry_replaced() {
    remote_files_.clear();
    files_.clear();
    archives_.clear();
    unreadable_packs_.clear();
    packs_read_ = 0;
    told_.clear();
    release_choice_.reset();
    ticks_.clear();
    notice_.clear();
}

void SubtitleSeasonViewModel::requests_ended() {
    open_episodes_.clear();
    set_activity({});
}

void SubtitleSeasonViewModel::load_files() {
    const auto& name = seasons_.at(season_).name;
    const subtitles::Scope scope = site().by_season()
        ? subtitles::Scope{.season = name.wanted.season.value_or(1), .episode = {}}
        : subtitles::Scope{};
    ask_for_files(scope, [this](QList<SiteFile> files) {
        entry_replaced();
        add_files(files);
        QStringList names;
        for (const auto& file : std::as_const(files_)) {
            names.append(file.name);
        }
        if (!release().isEmpty()) {
            release_choice_ = release();
        }
        plan();
        const bool unclear = subtitles::numbering_unclear(names);
        for (qsizetype index = 0; index < videos().size(); ++index) {
            if (episode_open(index, unclear)) {
                open_episodes_.append(*videos().at(index).wanted.episode);
            }
        }
        set_state(QStringLiteral("files"));
        ask_next_episode();
    });
}

void SubtitleSeasonViewModel::add_files(const QList<SiteFile>& files) {
    for (const auto& remote : files) {
        if (std::ranges::contains(remote_files_, remote.address, &SiteFile::address)) {
            continue;
        }
        for (auto file : remote.contents) {
            file.source = remote_files_.size();
            files_.append(file);
        }
        remote_files_.append(remote);
    }
}

bool SubtitleSeasonViewModel::episode_open(qsizetype index, bool numbering_unclear) const {
    const Video& video = videos().at(index);
    const auto& planned = plan_.videos.at(index);
    if (!video.wanted.episode) {
        return false;
    }
    // A season's list may leave out files, which the list of an episode has.
    return site().by_season()
        ? !planned.certain && !planned.shared && !video.missing && video.existing.isEmpty()
        : numbering_unclear && video.wanted.extra.isEmpty() && !planned.file;
}

void SubtitleSeasonViewModel::ask_next_episode() {
    if (open_episodes_.isEmpty()) {
        read_next_pack();
        return;
    }
    const int episode = open_episodes_.takeFirst();
    set_activity(tr("Asking %1 about episode %2…").arg(site().name()).arg(episode));
    const subtitles::Scope scope{.season = seasons_.at(season_).name.wanted.season.value_or(1),
                                 .episode = episode,
                                 .only_episode = true};
    site().files(
        *entry(), scope, context(),
        [this, episode](const Answer<QList<SiteFile>>& answer) {
            if (!answer.value) {
                // The others would end the same way.
                open_episodes_.clear();
                notice_ = failure_text(site().name(), answer.failure);
            } else {
                if (site().by_season()) {
                    add_files(*answer.value);
                }
                for (qsizetype index = 0; index < files_.size(); ++index) {
                    const auto& file = files_.at(index);
                    if (file.pack.isEmpty() &&
                        std::ranges::contains(*answer.value, remote_files_.at(file.source).address,
                                              &SiteFile::address)) {
                        told_[episode].append(index);
                    }
                }
            }
            plan();
            ask_next_episode();
        },
        Patience::long_run);
}

bool SubtitleSeasonViewModel::unread(qsizetype source) const {
    const auto& remote = remote_files_.at(source);
    return remote.kind == FileKind::pack && remote.contents.isEmpty() &&
        !archives_.contains(source) && !unreadable_packs_.contains(source);
}

// A pack is worth reading while a video lacks a file that is certain, unless
// its name says that it holds other episodes or languages.
bool SubtitleSeasonViewModel::pack_may_help(qsizetype source) const {
    const auto& facts = remote_files_.at(source).facts;
    if (!unread(source) ||
        subtitles::language_fit(facts, site().language()) == subtitles::LanguageFit::another) {
        return false;
    }
    for (qsizetype index = 0; index < videos().size(); ++index) {
        const Video& video = videos().at(index);
        const bool in_range = !facts.episodes || facts.episodes->single() ||
            facts.episodes->contains(video.wanted.episode.value_or(-1));
        if (video.wanted.episode && !video.missing && video.existing.isEmpty() &&
            !plan_.videos.at(index).certain && !plan_.videos.at(index).shared && in_range) {
            return true;
        }
    }
    return false;
}

void SubtitleSeasonViewModel::read_next_pack() {
    if (packs_read_ < kMostPacks && !site().by_season()) {
        for (qsizetype source = 0; source < remote_files_.size(); ++source) {
            if (pack_may_help(source)) {
                read_pack(source, false);
                return;
            }
        }
    }
    set_activity({});
}

void SubtitleSeasonViewModel::read_pack(qsizetype source, bool choose) {
    const SiteFile pack = remote_files_.at(source);
    ++packs_read_;
    set_activity(tr("Looking into %1…").arg(pack.name));
    site().download(
        pack, context(),
        [this, source, name = pack.name, choose](const Answer<subtitles::Downloaded>& answer) {
            if (answer.value) {
                add_pack(source, answer.value->bytes);
            } else {
                notice_ = joined({name, failure_text(site().name(), answer.failure)});
                unreadable_packs_.insert(source, notice_);
            }
            if (choose && archives_.contains(source)) {
                release_choice_ = name;
            }
            plan();
            read_next_pack();
        },
        Patience::long_run);
}

void SubtitleSeasonViewModel::add_pack(qsizetype source, const QByteArray& bytes) {
    const auto& pack = remote_files_.at(source);
    auto archive = subtitles::SubtitleArchive::open(bytes);
    if (!archive) {
        notice_ = tr("%1 could not be opened.").arg(pack.name);
        unreadable_packs_.insert(source, notice_);
        return;
    }
    if (pack.contents.isEmpty()) {
        for (auto file : site().read_pack(pack, archive->names())) {
            file.source = source;
            files_.append(file);
        }
    }
    archives_[source] = std::make_shared<subtitles::SubtitleArchive>(std::move(*archive));
}

void SubtitleSeasonViewModel::plan() {
    QList<subtitles::Wanted> wanted;
    for (const auto& video : videos()) {
        wanted.append(video.wanted);
        if (entry()) {
            site().know_entry(wanted.last(), *entry());
        }
    }
    plan_ = subtitles::plan_season(wanted, files_, told_, site().language(), release_choice_);
    QList<SeasonRow> rows;
    for (qsizetype index = 0; index < videos().size(); ++index) {
        const auto file = videos().at(index).missing ? std::nullopt : plan_.videos.at(index).file;
        const QString name = file ? files_.at(*file).name : QString();
        rows.append({.video = QFileInfo(videos().at(index).path).completeBaseName(),
                     .file = name.mid(name.lastIndexOf(u'/') + 1),
                     .detail = detail_of(index),
                     .ticked = ticked(index),
                     .progress = SeasonRow::Progress::none});
    }
    rows_.set_rows(rows);
    emit planChanged();
}

bool SubtitleSeasonViewModel::ticked(qsizetype index) const {
    const auto& planned = plan_.videos.at(index);
    if (!planned.file || videos().at(index).missing) {
        return false;
    }
    const auto tick = ticks_.constFind(index);
    if (tick != ticks_.cend() && tick->file == *planned.file) {
        return tick->ticked;
    }
    return planned.certain && videos().at(index).existing.isEmpty();
}

QString SubtitleSeasonViewModel::detail_of(qsizetype index) const {
    const Video& video = videos().at(index);
    const auto& planned = plan_.videos.at(index);
    if (video.missing) {
        return problem_text(subtitles::Problem::no_video);
    }
    QStringList parts;
    switch (planned.why) {
        case Why::no_episode:
            parts.append(tr("The name does not say which episode this is."));
            break;
        case Why::no_file:
            parts.append(tr("No file for episode %1.").arg(video.wanted.episode.value_or(0)));
            break;
        case Why::other_language:
            parts.append(tr("Episode %1 is there only in other languages.")
                             .arg(video.wanted.episode.value_or(0)));
            break;
        case Why::found: {
            const auto& file = files_.at(*planned.file);
            parts.append(language_text(file.facts));
            parts.append(lesser_text(file.facts));
            parts.append(numbering_text(file.facts, video.wanted));
            if (planned.told) {
                parts.append(tr("%1 takes it for this episode").arg(site().name()));
            }
            if (planned.shared) {
                parts.append(tr("Two videos are this episode"));
            }
            if (!file.pack.isEmpty()) {
                parts.append(tr("From %1").arg(file.pack + u'/' + file.facts.folder));
            } else if (planned.other_release) {
                parts.append(tr("From another release"));
            }
            break;
        }
    }
    if (!video.existing.isEmpty()) {
        parts.append(tr("Already has %1").arg(video.existing));
    }
    return joined(parts);
}

QStringList SubtitleSeasonViewModel::releases() const {
    QStringList names;
    for (const auto& release : plan_.releases) {
        names.append(release.isEmpty() ? tr("No Release Name") : release);
    }
    for (qsizetype source = 0; source < remote_files_.size(); ++source) {
        if (unread(source)) {
            names.append(remote_files_.at(source).name);
        }
    }
    return names;
}

int SubtitleSeasonViewModel::release_index() const {
    return int(plan_.releases.indexOf(plan_.release));
}

void SubtitleSeasonViewModel::chooseRelease(int index) {
    if (state() != QStringLiteral("files") || index < 0 || index >= releases().size()) {
        return;
    }
    if (index < plan_.releases.size()) {
        release_choice_ = plan_.releases.at(index);
        plan();
        return;
    }
    // A pack that has not been read yet.
    qsizetype place = index - plan_.releases.size();
    for (qsizetype source = 0; source < remote_files_.size(); ++source) {
        if (unread(source) && place-- == 0) {
            end_requests();
            read_pack(source, true);
            return;
        }
    }
}

int SubtitleSeasonViewModel::ticked_count() const {
    return int(std::ranges::count(rows_.rows(), true, &SeasonRow::ticked));
}

void SubtitleSeasonViewModel::setTicked(int row, bool ticked) {
    if (state() != QStringLiteral("files") || row < 0 || row >= plan_.videos.size() ||
        !plan_.videos.at(row).file) {
        return;
    }
    ticks_.insert(row, {.file = *plan_.videos.at(row).file, .ticked = ticked});
    plan();
}

void SubtitleSeasonViewModel::tickAll(bool ticked) {
    if (state() != QStringLiteral("files")) {
        return;
    }
    for (qsizetype row = 0; row < plan_.videos.size(); ++row) {
        if (const auto& file = plan_.videos.at(row).file) {
            ticks_.insert(row, {.file = *file, .ticked = ticked});
        }
    }
    plan();
}

void SubtitleSeasonViewModel::set_activity(const QString& activity) {
    if (activity_ != activity) {
        activity_ = activity;
        emit activityChanged();
    }
}

QString SubtitleSeasonViewModel::activity() const {
    const bool busy = !activity_.isEmpty() || (run_ && run_->running());
    return busy && site().waiting() ? tr("Waiting for %1…").arg(site().name()) : activity_;
}

void SubtitleSeasonViewModel::download() {
    if (state() != QStringLiteral("files") || ticked_count() == 0) {
        return;
    }
    QList<qsizetype> chosen;
    for (qsizetype index = 0; index < videos().size(); ++index) {
        if (rows_.rows().at(index).ticked) {
            chosen.append(index);
        }
    }
    run(chosen);
}

void SubtitleSeasonViewModel::continueDownload() {
    if (state() != QStringLiteral("finished")) {
        return;
    }
    QList<qsizetype> left;
    for (qsizetype job = 0; job < run_videos_.size(); ++job) {
        const State state = run_->results().at(job).state;
        if (state == State::failed || (stopped_ && state == State::canceled)) {
            left.append(run_videos_.at(job));
        }
    }
    if (!left.isEmpty()) {
        run(left);
    }
}

subtitles::DownloadJob SubtitleSeasonViewModel::job_for(const Video& video,
                                                        const subtitles::SeasonFile& file) {
    subtitles::DownloadJob job{
        .video = video.path, .duration = video.duration, .name = file.name, .fetch = {}};
    using Done = std::function<void(const subtitles::Fetched&)>;
    if (!file.pack.isEmpty()) {
        job.fetch = [this, file](QObject* context, Done done) {
            fetch_from_pack(file, context, std::move(done));
        };
        return job;
    }
    job.fetch = [this, remote = remote_files_.at(file.source)](QObject* context, Done done) {
        site().download(
            remote, context,
            [this, done = std::move(done)](const Answer<subtitles::Downloaded>& answer) {
                if (!answer.value) {
                    done(ended(answer.failure));
                } else if (answer.value->pack) {
                    done({.bytes = {}, .error = tr("This download holds no single subtitle.")});
                } else {
                    done({.bytes = answer.value->bytes,
                          .error = {},
                          .stop = false,
                          .name = answer.value->name});
                }
            },
            Patience::long_run);
    };
    return job;
}

subtitles::Fetched SubtitleSeasonViewModel::ended(Failure failure) {
    const QString text = failure_text(site().name(), failure);
    if (failure == Failure::quota_used_up) {
        stopped_ = true;
        notice_ = text;
        emit planChanged();
    }
    return {.bytes = {}, .error = text, .stop = stopped_};
}

subtitles::Fetched SubtitleSeasonViewModel::taken_from_pack(const subtitles::SeasonFile& file) {
    if (const auto reason = unreadable_packs_.constFind(file.source);
        reason != unreadable_packs_.cend()) {
        return {.bytes = {}, .error = *reason};
    }
    const auto bytes = archives_.at(file.source)->read_named(file.name);
    return {.bytes = bytes,
            .error = bytes ? QString() : tr("The file could not be taken out of the pack.")};
}

// The pack is fetched for the first video that needs it. The others take their
// files from it, or fail with it.
void SubtitleSeasonViewModel::fetch_from_pack(const subtitles::SeasonFile& file, QObject* context,
                                              std::function<void(const subtitles::Fetched&)> done) {
    if (archives_.contains(file.source) || unreadable_packs_.contains(file.source)) {
        QTimer::singleShot(0, context,
                           [this, file, done = std::move(done)] { done(taken_from_pack(file)); });
        return;
    }
    site().download(
        remote_files_.at(file.source), context,
        [this, file, done = std::move(done)](const Answer<subtitles::Downloaded>& answer) {
            if (answer.value) {
                add_pack(file.source, answer.value->bytes);
                done(taken_from_pack(file));
                return;
            }
            const auto end = ended(answer.failure);
            if (!end.stop) {
                unreadable_packs_.insert(file.source, end.error);
            }
            done(end);
        },
        Patience::long_run);
}

void SubtitleSeasonViewModel::run(const QList<qsizetype>& chosen) {
    // What was still being looked up no longer matters.
    end_requests();
    stopped_ = false;
    notice_.clear();
    if (site().by_season()) {
        // What went wrong with a pack may have passed.
        unreadable_packs_.clear();
    }
    QList<subtitles::DownloadJob> jobs;
    for (const auto index : chosen) {
        jobs.append(
            job_for(videos().at(index), std::as_const(files_).at(*plan_.videos.at(index).file)));
    }
    run_videos_ = chosen;
    const auto& data_root = site().data_root();
    const bool remember_choices = player::load_video_settings(data_root)
                                      .value(QStringLiteral("videoRememberPlaybackPosition"))
                                      .toBool();
    run_ = std::make_unique<subtitles::DownloadRun>(std::move(jobs), site().language(), data_root,
                                                    remember_choices);
    connect(run_.get(), &subtitles::DownloadRun::jobChanged, this,
            &SubtitleSeasonViewModel::show_progress);
    connect(run_.get(), &subtitles::DownloadRun::finished, this, [this] {
        if (count(State::saved) > 0) {
            // A pack is no release of the single files this is used to sort.
            const bool pack = std::ranges::any_of(files_, [this](const auto& file) {
                return !file.pack.isEmpty() && file.release == plan_.release;
            });
            remember(pack ? release() : plan_.release);
        }
        set_state(QStringLiteral("finished"));
        emit activityChanged();
        emit planChanged();
        emit progressChanged();
    });
    for (int job = 0; job < run_videos_.size(); ++job) {
        show_progress(job);
    }
    set_state(QStringLiteral("running"));
    run_->start();
}

void SubtitleSeasonViewModel::show_progress(int job) {
    using Progress = SeasonRow::Progress;
    const auto& result = run_->results().at(job);
    const qsizetype video = run_videos_.at(job);
    SeasonRow row = rows_.rows().at(video);
    switch (result.state) {
        case State::waiting:
            row.progress = Progress::waiting;
            row.detail = tr("Waiting");
            break;
        case State::running:
            row.progress = Progress::running;
            row.detail = tr("Downloading…");
            break;
        case State::saved:
            row.progress = Progress::saved;
            row.detail = joined(
                {tr("Saved as %1").arg(QFileInfo(result.installed.path).fileName()),
                 result.installed.beside_video
                     ? QString()
                     : tr("In Niratan's own folder, as the video's takes no new files; found again "
                          "only while playback positions are remembered"),
                 result.covers_little ? tr("Ends before the middle of the video") : QString()});
            break;
        case State::failed:
            row.progress = Progress::failed;
            row.detail = result.error.isEmpty() ? problem_text(result.problem) : result.error;
            break;
        case State::canceled:
            row.progress = Progress::canceled;
            row.detail = tr("Not downloaded");
            break;
    }
    rows_.set_row(video, row);
    emit progressChanged();
}

int SubtitleSeasonViewModel::count(State state) const {
    return run_ ? int(std::ranges::count(run_->results(), state, &subtitles::JobResult::state)) : 0;
}

int SubtitleSeasonViewModel::done_count() const {
    return count(State::saved) + count(State::failed);
}

QString SubtitleSeasonViewModel::summary() const {
    const auto part = [](const QString& text, int number) {
        return number > 0 ? text.arg(number) : QString();
    };
    return joined({tr("%1 saved").arg(count(State::saved)),
                   part(tr("%1 failed"), count(State::failed)),
                   part(tr("%1 not downloaded"), count(State::canceled))});
}

void SubtitleSeasonViewModel::cancel() {
    if (run_) {
        run_->cancel();
    }
}

void SubtitleSeasonViewModel::planAgain() {
    if (state() != QStringLiteral("finished")) {
        return;
    }
    run_.reset();
    run_videos_.clear();
    stopped_ = false;
    notice_.clear();
    ticks_.clear();
    look_for_existing();
    plan();
    set_state(QStringLiteral("files"));
    emit progressChanged();
}

}  // namespace niratan::viewmodels
