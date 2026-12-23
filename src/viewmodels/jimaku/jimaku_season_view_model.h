// SPDX-License-Identifier: GPL-3.0-or-later
//
// Japanese subtitles from Jimaku for the videos of a season.
//
// The videos are grouped by the title guessed from their names, one group at a
// time being shown. Each video gets the file services/subtitles/season_plan.h
// picks, or the reason there is none. When names leave an episode open Jimaku
// is asked about it, and when episodes are missing the packs that may hold them
// are read into memory, each once. Nothing is written until download().
//
// Only files that are certain are ticked, and only for videos without a
// Japanese subtitle beside them; the rest is for the user to tick. A run saves
// one video after another (see services/subtitles/download_run.h) and waits as
// long as Jimaku asks it to. cancel() and close() end it; what is saved stays.

#pragma once

#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

#include <map>
#include <memory>
#include <optional>

#include "services/subtitles/download_run.h"
#include "services/subtitles/season_plan.h"
#include "services/subtitles/subtitle_archive.h"
#include "viewmodels/jimaku/jimaku_title_view_model.h"
#include "viewmodels/jimaku/season_rows_model.h"

namespace niratan::viewmodels {

class JimakuSeasonViewModel : public JimakuTitleViewModel {
    Q_OBJECT
    QML_ELEMENT
    // The states it adds are files, running and finished.
    //
    // The titles found among the videos, and the one shown.
    Q_PROPERTY(QStringList seasons READ seasons NOTIFY changed)
    Q_PROPERTY(int seasonIndex READ season_index NOTIFY changed)
    Q_PROPERTY(niratan::viewmodels::SeasonRowsModel* rows READ rows CONSTANT)
    // The releases and packs the season can go by, and the one it does.
    Q_PROPERTY(QStringList releases READ releases NOTIFY planChanged)
    Q_PROPERTY(int releaseIndex READ release_index NOTIFY planChanged)
    Q_PROPERTY(int tickedCount READ ticked_count NOTIFY planChanged)
    // What is still being looked up or waited for; empty when nothing is.
    Q_PROPERTY(QString activity READ activity NOTIFY activityChanged)
    // What went wrong while looking; the plan holds without it.
    Q_PROPERTY(QString notice READ notice NOTIFY planChanged)
    // Of the run: how many videos are done with, of how many.
    Q_PROPERTY(int doneCount READ done_count NOTIFY progressChanged)
    Q_PROPERTY(int runCount READ run_count NOTIFY progressChanged)
    // How many were saved, failed and were not reached.
    Q_PROPERTY(QString summary READ summary NOTIFY progressChanged)
    Q_PROPERTY(int failedCount READ failed_count NOTIFY progressChanged)

   public:
    explicit JimakuSeasonViewModel(QObject* parent = nullptr);
    ~JimakuSeasonViewModel() override;

    QStringList seasons() const;
    int season_index() const { return season_; }
    SeasonRowsModel* rows() { return &rows_; }
    QStringList releases() const;
    int release_index() const;
    int ticked_count() const;
    QString activity() const;
    QString notice() const { return notice_; }
    int done_count() const;
    int run_count() const { return int(run_videos_.size()); }
    QString summary() const;
    int failed_count() const { return count(subtitles::JobResult::State::failed); }

    Q_INVOKABLE void open(const QStringList& videos);
    Q_INVOKABLE void close();
    Q_INVOKABLE void chooseSeason(int index);
    Q_INVOKABLE void chooseRelease(int index);
    Q_INVOKABLE void setTicked(int row, bool ticked);
    // Every video that has a file, or none.
    Q_INVOKABLE void tickAll(bool ticked);
    Q_INVOKABLE void download();
    Q_INVOKABLE void cancel();
    // Runs the videos that failed once more.
    Q_INVOKABLE void retryFailed();
    // From a finished run back to a plan of what is there now.
    Q_INVOKABLE void planAgain();

   signals:
    void planChanged();
    void activityChanged();
    void progressChanged();

   private:
    struct Video {
        QString path;
        subtitles::Wanted wanted;
        double duration = 0;
        // The name of a Japanese subtitle it already has.
        QString existing;
        // The library lists it, but the file is gone.
        bool missing = false;
    };
    struct Season {
        QString title;
        // Tells apart works of the same title.
        QString year;
        QList<Video> videos;
    };
    // The user's word on a video, about the file it was given for.
    struct Tick {
        qsizetype file = 0;
        bool ticked = false;
    };

    void load_files() override;
    void entry_replaced() override;
    void requests_ended() override;

    const QList<Video>& videos() const;
    void look_for_existing();
    void set_activity(const QString& activity);
    // Asks Jimaku about the next episode the names leave open, then reads packs.
    void ask_next_episode();
    void read_next_pack();
    void read_pack(const QString& name, bool choose);
    void add_pack(const QString& name, const QByteArray& bytes);
    bool pack_may_help(const QString& name) const;
    void plan();
    bool ticked(qsizetype video) const;
    QString detail_of(qsizetype video) const;

    void run(const QList<qsizetype>& videos);
    subtitles::DownloadJob job_for(const Video& video, const subtitles::SeasonFile& file);
    void show_progress(int job);
    int count(subtitles::JobResult::State state) const;

    QList<Season> seasons_;
    int season_ = 0;

    QList<jimaku::RemoteFile> remote_files_;
    // Those of remote_files_ that are text come first and in its order, then
    // those of the packs read.
    QList<subtitles::SeasonFile> files_;
    // By pack.
    std::map<QString, std::shared_ptr<subtitles::SubtitleArchive>> archives_;
    QSet<QString> unreadable_packs_;
    int packs_read_ = 0;
    QHash<int, QList<qsizetype>> told_;
    QList<int> open_episodes_;

    std::optional<QString> release_choice_;
    subtitles::SeasonPlan plan_;
    QHash<qsizetype, Tick> ticks_;
    QString activity_;
    QString notice_;
    SeasonRowsModel rows_;

    std::unique_ptr<subtitles::DownloadRun> run_;
    // The videos of the run's jobs.
    QList<qsizetype> run_videos_;
};

}  // namespace niratan::viewmodels
