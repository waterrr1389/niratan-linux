// SPDX-License-Identifier: GPL-3.0-or-later
//
// Fetches and saves subtitles for several videos, one after another. A job
// that fails does not stop the ones behind it. A saved subtitle becomes the
// video's remembered choice when choices are remembered; the videos of other
// jobs and everything else remembered about this one stay as they are.
//
// cancel(), and destroying the run, ends the running fetch; its video is left
// without a file. What is saved by then stays: a file is written whole or not
// at all (see subtitle_install.h).

#pragma once

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>

#include "services/subtitles/subtitle_install.h"

namespace niratan::subtitles {

struct Fetched {
    std::optional<QByteArray> bytes;
    // What to tell the user when there are none.
    QString error;
    // No other job can succeed either, as when a day's downloads are used up.
    // The run ends; this job and those behind it are canceled.
    bool stop = false;
    // The file's name when it is another than the job's.
    QString name = {};
};

struct DownloadJob {
    QString video;
    // 0 is unknown.
    double duration = 0;
    // The file's name on its site, which only tells its format.
    QString name;
    // Calls back once, unless `context` is destroyed first.
    std::function<void(QObject* context, std::function<void(const Fetched&)>)> fetch;
};

struct JobResult {
    enum class State { waiting, running, saved, failed, canceled };

    State state = State::waiting;
    // Why it failed: a problem with the file, or else the fetch's error.
    Problem problem = Problem::none;
    QString error;
    Installed installed;
    bool covers_little = false;
};

class DownloadRun : public QObject {
    Q_OBJECT

   public:
    // `remember` makes a saved subtitle the video's remembered choice.
    DownloadRun(QList<DownloadJob> jobs, QString language, std::filesystem::path data_root,
                bool remember, QObject* parent = nullptr);
    ~DownloadRun() override;

    const QList<JobResult>& results() const { return results_; }
    bool running() const { return context_ != nullptr; }

    void start();
    void cancel();

   signals:
    void jobChanged(int index);
    // After the last job, or cancel().
    void finished();

   private:
    void next();
    void end();
    void finish_job(const Fetched& fetched);
    void set_state(int index, JobResult::State state);

    QList<DownloadJob> jobs_;
    QList<JobResult> results_;
    QString language_;
    std::filesystem::path data_root_;
    bool remember_;
    int current_ = -1;
    // Lives as long as the run goes on.
    std::unique_ptr<QObject> context_;
};

}  // namespace niratan::subtitles
