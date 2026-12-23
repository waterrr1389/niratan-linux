// SPDX-License-Identifier: GPL-3.0-or-later

#include "jimaku_season_view_model.h"

#include <QCollator>
#include <QFileInfo>

#include <algorithm>
#include <utility>

#include "jimaku_account_view_model.h"
#include "services/player/playback_history.h"
#include "services/player/video_settings.h"
#include "services/subtitles/existing_subtitle.h"
#include "subtitle_texts.h"

namespace niratan::viewmodels {

using jimaku::Answer;
using jimaku::Patience;
using jimaku::RemoteFile;
using subtitles::FileKind;
using State = subtitles::JobResult::State;
using Why = subtitles::PlannedFile::Why;

namespace {

// Each is held in memory while the panel is open.
constexpr int kMostPacks = 3;

}  // namespace

JimakuSeasonViewModel::JimakuSeasonViewModel(QObject* parent) : JimakuTitleViewModel(parent) {
    connect(&account().client(), &jimaku::Client::waitingChanged, this,
            &JimakuSeasonViewModel::activityChanged);
}

// The requests end after this object's own part is gone, and the client tells of
// each that it held back.
JimakuSeasonViewModel::~JimakuSeasonViewModel() {
    account().client().disconnect(this);
}

QStringList JimakuSeasonViewModel::seasons() const {
    QStringList titles;
    for (const auto& season : seasons_) {
        const QString title = season.title.isEmpty() ? tr("Unknown Title") : season.title;
        titles.append(season.year.isEmpty() ? title
                                            : title + QStringLiteral(" (%1)").arg(season.year));
    }
    return titles;
}

const QList<JimakuSeasonViewModel::Video>& JimakuSeasonViewModel::videos() const {
    static const QList<Video> none;
    return seasons_.isEmpty() ? none : seasons_.at(season_).videos;
}

void JimakuSeasonViewModel::open(const QStringList& paths) {
    close();
    const auto states = player::PlaybackHistory::at_data_root().states_for(
        QSet<QString>(paths.begin(), paths.end()));
    for (const auto& path : paths) {
        const QString title = subtitles::season_title(path);
        const auto wanted = subtitles::wanted_for(path, kJimakuLanguage);
        auto season = std::ranges::find_if(seasons_, [&](const Season& known) {
            return known.title == title && known.year == wanted.year;
        });
        if (season == seasons_.end()) {
            season = seasons_.insert(seasons_.end(),
                                     Season{.title = title, .year = wanted.year, .videos = {}});
        }
        season->videos.append({.path = path,
                               .wanted = wanted,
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

void JimakuSeasonViewModel::close() {
    cancel();
    end_requests();
    run_.reset();
    run_videos_.clear();
    seasons_.clear();
    season_ = 0;
    entry_replaced();
    forget_title();
    plan();
    emit progressChanged();
}

void JimakuSeasonViewModel::chooseSeason(int index) {
    if (index < 0 || index >= seasons_.size() || run_) {
        return;
    }
    end_requests();
    forget_title();
    season_ = index;
    entry_replaced();
    look_for_existing();
    find_title(seasons_.at(index).title, seasons_.at(index).year);
}

void JimakuSeasonViewModel::look_for_existing() {
    if (seasons_.isEmpty()) {
        return;
    }
    subtitles::SidecarFolders folders;
    for (auto& video : seasons_[season_].videos) {
        video.existing = subtitles::existing_subtitle(
            video.path, kJimakuLanguage,
            subtitles::subtitle_folders(video.path, account().store().data_root()), folders);
    }
}

void JimakuSeasonViewModel::entry_replaced() {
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

void JimakuSeasonViewModel::requests_ended() {
    open_episodes_.clear();
    set_activity({});
}

void JimakuSeasonViewModel::load_files() {
    ask_for_files([this](QList<RemoteFile> files) {
        entry_replaced();
        // The text files come first, so that an index into files_ below
        // their number is one into remote_files_ as well.
        remote_files_ = std::move(files);
        std::ranges::stable_partition(remote_files_, [](const RemoteFile& file) {
            return subtitles::kind_of(file.name) == FileKind::text;
        });
        QStringList names;
        for (const auto& file : remote_files_) {
            if (subtitles::kind_of(file.name) == FileKind::text) {
                names.append(file.name);
                files_.append(subtitles::season_file(file.name));
            }
        }
        if (!release().isEmpty()) {
            release_choice_ = release();
        }
        plan();
        const bool unclear = subtitles::numbering_unclear(names);
        for (qsizetype index = 0; unclear && index < videos().size(); ++index) {
            const auto& wanted = videos().at(index).wanted;
            if (wanted.episode && wanted.extra.isEmpty() && !plan_.videos.at(index).file) {
                open_episodes_.append(*wanted.episode);
            }
        }
        set_state(QStringLiteral("files"));
        ask_next_episode();
    });
}

void JimakuSeasonViewModel::ask_next_episode() {
    if (open_episodes_.isEmpty()) {
        read_next_pack();
        return;
    }
    const int episode = open_episodes_.takeFirst();
    set_activity(tr("Asking Jimaku about episode %1…").arg(episode));
    account().client().files(
        entry()->id, episode, context(),
        [this, episode](const Answer<QList<RemoteFile>>& answer) {
            if (!answer.value) {
                // The others would end the same way.
                open_episodes_.clear();
                notice_ = jimaku_failure_text(answer.failure);
            } else {
                for (qsizetype index = 0; index < remote_files_.size(); ++index) {
                    if (index < files_.size() && files_.at(index).pack.isEmpty() &&
                        answer.value->contains(remote_files_.at(index))) {
                        told_[episode].append(index);
                    }
                }
            }
            plan();
            ask_next_episode();
        },
        Patience::long_run);
}

// A pack is worth reading while a video lacks a file that is certain, unless
// its name says that it holds other episodes or languages.
bool JimakuSeasonViewModel::pack_may_help(const QString& name) const {
    const auto facts = subtitles::facts_of(name);
    if (subtitles::kind_of(name) != FileKind::pack || archives_.contains(name) ||
        unreadable_packs_.contains(name) ||
        subtitles::language_fit(facts, kJimakuLanguage) == subtitles::LanguageFit::another) {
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

void JimakuSeasonViewModel::read_next_pack() {
    const auto pack = std::ranges::find_if(
        remote_files_, [this](const RemoteFile& file) { return pack_may_help(file.name); });
    if (packs_read_ >= kMostPacks || pack == remote_files_.end()) {
        set_activity({});
        return;
    }
    read_pack(pack->name, false);
}

void JimakuSeasonViewModel::read_pack(const QString& name, bool choose) {
    const auto pack = std::ranges::find(remote_files_, name, &RemoteFile::name);
    ++packs_read_;
    set_activity(tr("Looking into %1…").arg(name));
    account().client().download(
        *pack, context(),
        [this, name, choose](const Answer<QByteArray>& answer) {
            if (answer.value) {
                add_pack(name, *answer.value);
            } else {
                unreadable_packs_.insert(name);
                notice_ = joined({name, jimaku_failure_text(answer.failure)});
            }
            if (choose && archives_.contains(name)) {
                release_choice_ = name;
            }
            plan();
            read_next_pack();
        },
        Patience::long_run);
}

void JimakuSeasonViewModel::add_pack(const QString& name, const QByteArray& bytes) {
    auto archive = subtitles::SubtitleArchive::open(bytes);
    if (!archive) {
        unreadable_packs_.insert(name);
        notice_ = tr("%1 could not be opened.").arg(name);
        return;
    }
    for (const auto& file : archive->names()) {
        files_.append(subtitles::season_file(file, name));
    }
    archives_[name] = std::make_shared<subtitles::SubtitleArchive>(std::move(*archive));
}

void JimakuSeasonViewModel::plan() {
    QList<subtitles::Wanted> wanted;
    for (const auto& video : videos()) {
        wanted.append(video.wanted);
        know_entry(wanted.last());
    }
    plan_ = subtitles::plan_season(wanted, files_, told_, kJimakuLanguage, release_choice_);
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

bool JimakuSeasonViewModel::ticked(qsizetype index) const {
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

QString JimakuSeasonViewModel::detail_of(qsizetype index) const {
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
            parts.append(numbering_text(file.facts, video.wanted));
            if (planned.told) {
                parts.append(tr("Jimaku takes it for this episode"));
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

QStringList JimakuSeasonViewModel::releases() const {
    QStringList names;
    for (const auto& release : plan_.releases) {
        names.append(release.isEmpty() ? tr("No Release Name") : release);
    }
    for (const auto& file : remote_files_) {
        if (subtitles::kind_of(file.name) == FileKind::pack && !archives_.contains(file.name) &&
            !unreadable_packs_.contains(file.name)) {
            names.append(file.name);
        }
    }
    return names;
}

int JimakuSeasonViewModel::release_index() const {
    return int(plan_.releases.indexOf(plan_.release));
}

void JimakuSeasonViewModel::chooseRelease(int index) {
    if (state() != QStringLiteral("files") || index < 0 || index >= releases().size()) {
        return;
    }
    if (index < plan_.releases.size()) {
        release_choice_ = plan_.releases.at(index);
        plan();
        return;
    }
    // A pack that has not been read yet.
    const QString pack = releases().at(index);
    end_requests();
    read_pack(pack, true);
}

int JimakuSeasonViewModel::ticked_count() const {
    return int(std::ranges::count(rows_.rows(), true, &SeasonRow::ticked));
}

void JimakuSeasonViewModel::setTicked(int row, bool ticked) {
    if (state() != QStringLiteral("files") || row < 0 || row >= plan_.videos.size() ||
        !plan_.videos.at(row).file) {
        return;
    }
    ticks_.insert(row, {.file = *plan_.videos.at(row).file, .ticked = ticked});
    plan();
}

void JimakuSeasonViewModel::tickAll(bool ticked) {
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

void JimakuSeasonViewModel::set_activity(const QString& activity) {
    if (activity_ != activity) {
        activity_ = activity;
        emit activityChanged();
    }
}

QString JimakuSeasonViewModel::activity() const {
    const bool busy = !activity_.isEmpty() || (run_ && run_->running());
    return busy && account().client().waiting() ? tr("Waiting for Jimaku…") : activity_;
}

void JimakuSeasonViewModel::download() {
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

void JimakuSeasonViewModel::retryFailed() {
    if (state() != QStringLiteral("finished")) {
        return;
    }
    QList<qsizetype> failed;
    for (qsizetype job = 0; job < run_videos_.size(); ++job) {
        if (run_->results().at(job).state == State::failed) {
            failed.append(run_videos_.at(job));
        }
    }
    if (!failed.isEmpty()) {
        run(failed);
    }
}

subtitles::DownloadJob JimakuSeasonViewModel::job_for(const Video& video,
                                                      const subtitles::SeasonFile& file) {
    subtitles::DownloadJob job{
        .video = video.path, .duration = video.duration, .name = file.name, .fetch = {}};
    using Done = std::function<void(const subtitles::Fetched&)>;
    if (!file.pack.isEmpty()) {
        const auto archive = archives_.at(file.pack);
        job.fetch = [archive, name = file.name](QObject* context, Done done) {
            QTimer::singleShot(0, context, [archive, name, done = std::move(done)] {
                const auto bytes = archive->read(archive->names().indexOf(name));
                done({.bytes = bytes,
                      .error =
                          bytes ? QString() : tr("The file could not be taken out of the pack.")});
            });
        };
        return job;
    }
    const RemoteFile remote = remote_files_.at(&file - files_.constData());
    job.fetch = [&client = account().client(), remote](QObject* context, Done done) {
        client.download(
            remote, context,
            [done = std::move(done)](const Answer<QByteArray>& answer) {
                done({.bytes = answer.value, .error = jimaku_failure_text(answer.failure)});
            },
            Patience::long_run);
    };
    return job;
}

void JimakuSeasonViewModel::run(const QList<qsizetype>& chosen) {
    // What was still being looked up no longer matters.
    end_requests();
    QList<subtitles::DownloadJob> jobs;
    for (const auto index : chosen) {
        jobs.append(
            job_for(videos().at(index), std::as_const(files_).at(*plan_.videos.at(index).file)));
    }
    run_videos_ = chosen;
    const auto& data_root = account().store().data_root();
    const bool remember_choices = player::load_video_settings(data_root)
                                      .value(QStringLiteral("videoRememberPlaybackPosition"))
                                      .toBool();
    run_ = std::make_unique<subtitles::DownloadRun>(std::move(jobs), kJimakuLanguage, data_root,
                                                    remember_choices);
    connect(run_.get(), &subtitles::DownloadRun::jobChanged, this,
            &JimakuSeasonViewModel::show_progress);
    connect(run_.get(), &subtitles::DownloadRun::finished, this, [this] {
        if (count(State::saved) > 0) {
            // A pack is no release of the single files this is used to sort.
            const bool pack = archives_.contains(plan_.release);
            remember(pack ? release() : plan_.release);
        }
        set_state(QStringLiteral("finished"));
        emit activityChanged();
        emit progressChanged();
    });
    for (int job = 0; job < run_videos_.size(); ++job) {
        show_progress(job);
    }
    set_state(QStringLiteral("running"));
    run_->start();
}

void JimakuSeasonViewModel::show_progress(int job) {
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

int JimakuSeasonViewModel::count(State state) const {
    return run_ ? int(std::ranges::count(run_->results(), state, &subtitles::JobResult::state)) : 0;
}

int JimakuSeasonViewModel::done_count() const {
    return count(State::saved) + count(State::failed);
}

QString JimakuSeasonViewModel::summary() const {
    const auto part = [](const QString& text, int number) {
        return number > 0 ? text.arg(number) : QString();
    };
    return joined({tr("%1 saved").arg(count(State::saved)),
                   part(tr("%1 failed"), count(State::failed)),
                   part(tr("%1 not downloaded"), count(State::canceled))});
}

void JimakuSeasonViewModel::cancel() {
    if (run_) {
        run_->cancel();
    }
}

void JimakuSeasonViewModel::planAgain() {
    if (state() != QStringLiteral("finished")) {
        return;
    }
    run_.reset();
    run_videos_.clear();
    ticks_.clear();
    look_for_existing();
    plan();
    set_state(QStringLiteral("files"));
    emit progressChanged();
}

}  // namespace niratan::viewmodels
