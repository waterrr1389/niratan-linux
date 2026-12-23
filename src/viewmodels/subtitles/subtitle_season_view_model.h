// SPDX-License-Identifier: GPL-3.0-or-later
//
// Subtitles from Jimaku or SubDL for the videos of a season.
//
// The videos are grouped by the title guessed from their names, one group at a
// time being shown. Each video gets the file services/subtitles/season_plan.h
// picks, or the reason there is none. When names leave an episode open the site
// is asked about it, and when episodes are missing the packs that may hold them
// are read into memory, each once; where downloads are few and packs tell what
// they hold, that waits for download(). Nothing is written until then.
//
// Only files that are certain are ticked, and only for videos without a
// subtitle in the site's language beside them; the rest is for the user to tick. A run saves
// one video after another (see services/subtitles/download_run.h) and waits as
// long as the site asks it to. cancel() and close() end it, and so does a site
// that gives no more downloads today; what is saved stays, and
// continueDownload() goes on with the rest, also with packs read before.

#pragma once

#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

#include <functional>
#include <map>
#include <memory>
#include <optional>

#include "services/subtitles/download_run.h"
#include "services/subtitles/season_plan.h"
#include "services/subtitles/subtitle_archive.h"
#include "viewmodels/subtitles/subtitle_title_view_model.h"
#include "viewmodels/subtitles/season_rows_model.h"

namespace niratan::viewmodels {

class SubtitleSeasonViewModel : public SubtitleTitleViewModel {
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
    // The site ended the run; the notice tells why.
    Q_PROPERTY(bool stopped READ stopped NOTIFY progressChanged)

   public:
    explicit SubtitleSeasonViewModel(QObject* parent = nullptr);
    ~SubtitleSeasonViewModel() override;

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
    bool stopped() const { return stopped_; }

    Q_INVOKABLE void open(const QStringList& videos);
    Q_INVOKABLE void close();
    Q_INVOKABLE void chooseSeason(int index);
    Q_INVOKABLE void chooseRelease(int index);
    Q_INVOKABLE void setTicked(int row, bool ticked);
    // Every video that has a file, or none.
    Q_INVOKABLE void tickAll(bool ticked);
    Q_INVOKABLE void download();
    Q_INVOKABLE void cancel();
    // Runs the videos that failed once more, and after a run the site ended
    // also those it did not reach.
    Q_INVOKABLE void continueDownload();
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
        // The name of a subtitle in the site's language that it already has.
        QString existing;
        // The library lists it, but the file is gone.
        bool missing = false;
    };
    struct Season {
        subtitles::VideoName name;
        QList<Video> videos;
    };
    // The user's word on a video, about the file it was given for.
    struct Tick {
        qsizetype file = 0;
        bool ticked = false;
    };

    void load_files() override;
    void open_again() override;
    bool site_may_change() const override { return run_ == nullptr; }
    void entry_replaced() override;
    void requests_ended() override;

    const QList<Video>& videos() const;
    void look_for_existing();
    void set_activity(const QString& activity);
    // Adds what is not known yet.
    void add_files(const QList<subtitles::SiteFile>& files);
    // Whether the site has to be asked about the video's episode by itself.
    bool episode_open(qsizetype video, bool numbering_unclear) const;
    // Asks the site about the next episode that is open, then reads packs.
    void ask_next_episode();
    void read_next_pack();
    void read_pack(qsizetype source, bool choose);
    void add_pack(qsizetype source, const QByteArray& bytes);
    bool pack_may_help(qsizetype source) const;
    // A pack that does not say what it holds and was not read yet.
    bool unread(qsizetype source) const;
    void plan();
    bool ticked(qsizetype video) const;
    QString detail_of(qsizetype video) const;

    void run(const QList<qsizetype>& videos);
    void fetch_from_pack(const subtitles::SeasonFile& file, QObject* context,
                         std::function<void(const subtitles::Fetched&)> done);
    subtitles::Fetched taken_from_pack(const subtitles::SeasonFile& file);
    // The failure as a job's end, which may be the run's as well.
    subtitles::Fetched ended(remote::Failure failure);
    subtitles::DownloadJob job_for(const Video& video, const subtitles::SeasonFile& file);
    void show_progress(int job);
    int count(subtitles::JobResult::State state) const;

    QStringList paths_;
    QList<Season> seasons_;
    int season_ = 0;

    QList<subtitles::SiteFile> remote_files_;
    // The subtitles known to be in them; `source` is an index into them.
    QList<subtitles::SeasonFile> files_;
    // By the same index.
    std::map<qsizetype, std::shared_ptr<subtitles::SubtitleArchive>> archives_;
    // Why a pack gives nothing.
    QHash<qsizetype, QString> unreadable_packs_;
    int packs_read_ = 0;
    QHash<int, QList<qsizetype>> told_;
    QList<int> open_episodes_;

    std::optional<QString> release_choice_;
    subtitles::SeasonPlan plan_;
    QHash<qsizetype, Tick> ticks_;
    QString activity_;
    QString notice_;
    SeasonRowsModel rows_;

    bool stopped_ = false;
    std::unique_ptr<subtitles::DownloadRun> run_;
    // The videos of the run's jobs.
    QList<qsizetype> run_videos_;
};

}  // namespace niratan::viewmodels
