// SPDX-License-Identifier: GPL-3.0-or-later
//
// The subtitles beside a video, told from their names.

#pragma once

#include <QFileInfo>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

namespace niratan::subtitles {

// What a name says after the video's own: ".ja", ".ja.2" or " ja.forced".
struct SidecarName {
    // As in FileFacts. Only read from the end, as what stands before belongs to
    // a title.
    QStringList languages;
    // The highest was saved last (see subtitle_install.h).
    int copy = 1;
    // Only the lines forced on every viewer, or signs.
    bool forced = false;
};

SidecarName sidecar_name(const QString& suffix);

struct Sidecar {
    QFileInfo file;
    // What follows the video's name; empty for the name alone.
    QString suffix;
};

// The subtitles beside videos, listing each folder once.
class SidecarFolders {
   public:
    // Those in `folder` named after the video, in no order. Hidden ones are
    // left out, and so are those of another video there whose longer name
    // begins like this one's: "Movie 2.ja.srt" is not of "Movie.mkv".
    QList<Sidecar> sidecars(const QString& video_path, const QString& folder);

   private:
    struct Folder {
        QFileInfoList subtitles;
        QStringList videos;
    };

    QHash<QString, Folder> folders_;
};

}  // namespace niratan::subtitles
