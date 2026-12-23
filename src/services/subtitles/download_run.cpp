// SPDX-License-Identifier: GPL-3.0-or-later

#include "download_run.h"

#include <QFileInfo>
#include <QTimer>

#include <utility>

#include "services/player/playback_history.h"

namespace niratan::subtitles {

using State = JobResult::State;

DownloadRun::DownloadRun(QList<DownloadJob> jobs, QString language, std::filesystem::path data_root,
                         bool remember, QObject* parent)
    : QObject(parent), jobs_(std::move(jobs)), results_(jobs_.size()),
      language_(std::move(language)), data_root_(std::move(data_root)), remember_(remember) {}

DownloadRun::~DownloadRun() = default;

void DownloadRun::start() {
    if (!running() && current_ < 0) {
        context_ = std::make_unique<QObject>();
        QTimer::singleShot(0, context_.get(), [this] { next(); });
    }
}

void DownloadRun::cancel() {
    if (running()) {
        end();
    }
}

void DownloadRun::end() {
    context_.reset();
    for (int index = 0; index < results_.size(); ++index) {
        if (results_[index].state == State::waiting || results_[index].state == State::running) {
            set_state(index, State::canceled);
        }
    }
    emit finished();
}

void DownloadRun::set_state(int index, State state) {
    results_[index].state = state;
    emit jobChanged(index);
}

void DownloadRun::next() {
    if (++current_ >= jobs_.size()) {
        context_.reset();
        emit finished();
        return;
    }
    // Whoever hears of the state may cancel the run.
    const QPointer<QObject> context = context_.get();
    set_state(current_, State::running);
    if (!context) {
        return;
    }
    if (!QFileInfo(jobs_[current_].video).isFile()) {
        results_[current_].problem = Problem::no_video;
        finish_job({});
        return;
    }
    jobs_[current_].fetch(context, [this](const Fetched& fetched) { finish_job(fetched); });
}

void DownloadRun::finish_job(const Fetched& fetched) {
    const DownloadJob& job = jobs_[current_];
    JobResult& result = results_[current_];
    result.error = fetched.error;
    if (fetched.stop) {
        // The fetch that calls back belongs to the context.
        QTimer::singleShot(0, context_.get(), [this] { end(); });
        return;
    }
    if (fetched.bytes) {
        const auto checked =
            check_subtitle(*fetched.bytes, fetched.name.isEmpty() ? job.name : fetched.name,
                           job.duration, language_);
        result.installed = install_subtitle(checked, job.video, language_,
                                            subtitle_folders(job.video, data_root_));
        result.problem = result.installed.problem;
        result.covers_little = checked.covers_little;
    }
    const bool saved = !result.installed.path.isEmpty();
    if (saved && remember_) {
        // Read and written in one go, so what the player saves meanwhile stays.
        player::PlaybackHistory::at_data_root().save_subtitle_selection(job.video,
                                                                        result.installed.path);
    }
    const QPointer<QObject> context = context_.get();
    set_state(current_, saved ? State::saved : State::failed);
    if (context) {
        QTimer::singleShot(0, context, [this] { next(); });
    }
}

}  // namespace niratan::subtitles
