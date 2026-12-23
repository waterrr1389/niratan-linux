// SPDX-License-Identifier: GPL-3.0-or-later
//
// Finding a Japanese subtitle on Jimaku for one video.
//
// The title is guessed from the file's name. The entry the user confirmed for
// it before, or else the only one of exactly that name, is taken; otherwise the
// user picks one. Its files are narrowed to the video's episode, and a pack is
// opened to find the episode in it. A file is saved beside the video (see
// services/subtitles/subtitle_install.h) and handed on with installed().
//
// Everything asked for one video ends when another is opened or close() is
// called, so no late answer reaches the wrong video.

#pragma once

#include <QObject>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include <memory>
#include <optional>

#include "services/jimaku/jimaku_account.h"
#include "services/subtitles/subtitle_archive.h"
#include "services/subtitles/subtitle_match.h"

namespace niratan::viewmodels {

class JimakuSearchViewModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    // idle, needsKey, loading, choosing, files, saved or failed.
    Q_PROPERTY(QString state READ state NOTIFY changed)
    // Why the state is needsKey or failed, and what to know about a saved file.
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(QString query READ query NOTIFY changed)
    // Rows of {title, detail}.
    Q_PROPERTY(QVariantList candidates READ candidates NOTIFY changed)
    // A search can be left for the entry shown before it.
    Q_PROPERTY(bool canCancel READ can_cancel NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString pageUrl READ page_url NOTIFY changed)
    // -1 for any; a film has none.
    Q_PROPERTY(int episode READ episode NOTIFY filesChanged)
    Q_PROPERTY(bool movie READ movie NOTIFY changed)
    Q_PROPERTY(bool showAll READ show_all NOTIFY filesChanged)
    // The name of the pack whose files are shown; empty for the entry's own.
    Q_PROPERTY(QString pack READ pack NOTIFY filesChanged)
    // Rows of {name, detail, kind, suggested}, the kind being file, pack or
    // closedPack.
    Q_PROPERTY(QVariantList files READ files NOTIFY filesChanged)
    // What to know about the files shown; empty when there is nothing.
    Q_PROPERTY(QString notice READ notice NOTIFY filesChanged)
    // The row being downloaded, -1 for none.
    Q_PROPERTY(int downloadingRow READ downloading_row NOTIFY downloadChanged)
    Q_PROPERTY(QString downloadError READ download_error NOTIFY downloadChanged)

   public:
    explicit JimakuSearchViewModel(QObject* parent = nullptr);

    QString state() const { return state_; }
    QString message() const { return message_; }
    QString query() const { return query_; }
    QVariantList candidates() const;
    bool can_cancel() const { return entry_ && searching_; }
    QString title() const { return entry_ ? entry_->name : QString(); }
    QString page_url() const;
    int episode() const { return episode_.value_or(-1); }
    bool movie() const { return entry_ && entry_->movie; }
    bool show_all() const { return show_all_; }
    QString pack() const { return pack_name_; }
    QVariantList files() const;
    QString notice() const;
    int downloading_row() const { return downloading_row_; }
    QString download_error() const { return download_error_; }

    // A duration of 0 is unknown.
    Q_INVOKABLE void open(const QUrl& video, double duration);
    Q_INVOKABLE void close();
    Q_INVOKABLE void retry();
    Q_INVOKABLE void search(const QString& text);
    Q_INVOKABLE void cancelSearch();
    Q_INVOKABLE void chooseEntry(int index);
    Q_INVOKABLE void setEpisode(int episode);
    Q_INVOKABLE void setShowAll(bool all);
    Q_INVOKABLE void leavePack();
    Q_INVOKABLE void download(int row);

   signals:
    void changed();
    void filesChanged();
    void downloadChanged();
    // A subtitle is saved for the video. The state is saved when there is
    // something to tell about it, otherwise unchanged.
    void installed(const QUrl& subtitle);

   private:
    struct Row {
        subtitles::FileKind kind = subtitles::FileKind::text;
        // Into names().
        qsizetype file = 0;
        bool suggested = false;
    };

    // Ends every request of the video or work shown so far.
    QObject* restart();
    void set_state(const QString& state, const QString& message = {});
    void fail(jimaku::Failure failure);
    void find();
    void show_entry(const jimaku::Entry& entry);
    void load_files();
    void ask_for_episode();
    void take_episode_files(const QList<jimaku::RemoteFile>& files);

    // The names shown: the opened pack's, else the entry's.
    QStringList names() const;
    subtitles::Wanted wanted() const;
    void build_rows();
    QString detail_of(const QString& name) const;

    void end_download(const QString& error);
    void open_pack(const QString& name, const QByteArray& bytes);
    void save_from_pack(qsizetype file);
    void save(const QString& name, const QByteArray& bytes);

    std::shared_ptr<jimaku::Account> account_;
    // What the running requests belong to.
    std::unique_ptr<QObject> context_;

    QUrl video_;
    double duration_ = 0;
    QString guessed_;
    std::optional<int> episode_;
    // Of the file downloaded last for this title.
    QString release_;

    QString state_ = QStringLiteral("idle");
    QString message_;
    QString query_;
    bool searching_ = false;
    QList<jimaku::Entry> candidates_;
    std::optional<jimaku::Entry> entry_;
    QList<jimaku::RemoteFile> remote_files_;
    // Files Jimaku takes for the episode, though their names say otherwise or
    // nothing.
    QSet<qsizetype> episode_files_;
    QTimer episode_timer_;

    bool show_all_ = false;
    std::optional<subtitles::SubtitleArchive> pack_files_;
    QString pack_name_;
    subtitles::Matched matched_;
    QList<Row> rows_;
    int downloading_row_ = -1;
    QString download_error_;
};

}  // namespace niratan::viewmodels
