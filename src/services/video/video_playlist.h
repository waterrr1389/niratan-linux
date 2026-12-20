// SPDX-License-Identifier: GPL-3.0-or-later
//
// The folder listing the video inspector shows as its episode list.
//
// `playlist_directory_urls` returns every non-hidden regular file of one
// directory, so the caller can sort and filter with `make_video_playlist`.
//
// `make_video_playlist` is pure: it keeps files with a playlist extension (a
// narrower set than the library scan's in media_types.h), orders them by file
// name with the natural, case-insensitive collator, and reports the position
// of the current file, or -1 when it is not listed. The current file is
// compared by standardized absolute path, so two spellings of it match.
//
// Nothing here touches the playback history. A caller that opens an episode
// reports the URL to the page, which owns the file change.

#pragma once

#include <QList>
#include <QString>
#include <QUrl>

namespace niratan::video {

struct VideoPlaylist {
    QList<QUrl> items;
    int currentIndex = -1;  // -1 when absent

    bool operator==(const VideoPlaylist&) const = default;
};

// Directory entries in unspecified order; the reader does not sort.
QList<QUrl> playlist_directory_urls(const QString& directoryPath);

VideoPlaylist make_video_playlist(const QList<QUrl>& urls, const QUrl& currentUrl);

}  // namespace niratan::video
