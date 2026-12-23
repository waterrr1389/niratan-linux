// SPDX-License-Identifier: GPL-3.0-or-later
//
// Finding a Japanese subtitle on Jimaku for one video.
//
// The title is guessed from the file's name (see JimakuTitleViewModel). Its files are narrowed to
// the video's episode, and a pack is opened to find the episode in it. A file is saved beside the
// video (see services/subtitles/subtitle_install.h) and handed on with installed().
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

#include "services/subtitles/subtitle_archive.h"
#include "services/subtitles/subtitle_match.h"
#include "viewmodels/jimaku/jimaku_title_view_model.h"

namespace niratan::viewmodels {

class JimakuSearchViewModel : public JimakuTitleViewModel {
    Q_OBJECT
    QML_ELEMENT
    // The states it adds are files and saved.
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

    int episode() const { return wanted_.episode.value_or(-1); }
    bool movie() const { return entry() && entry()->movie; }
    bool show_all() const { return show_all_; }
    QString pack() const { return pack_name_; }
    QVariantList files() const;
    QString notice() const;
    int downloading_row() const { return downloading_row_; }
    QString download_error() const { return download_error_; }

    // A duration of 0 is unknown.
    Q_INVOKABLE void open(const QUrl& video, double duration);
    Q_INVOKABLE void close();
    Q_INVOKABLE void setEpisode(int episode);
    Q_INVOKABLE void setShowAll(bool all);
    Q_INVOKABLE void leavePack();
    Q_INVOKABLE void download(int row);

   signals:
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

    void load_files() override;
    void entry_replaced() override;
    void requests_ended() override;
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

    QUrl video_;
    double duration_ = 0;
    // What the video's name asks for; the user may change the episode.
    subtitles::Wanted wanted_;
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
