// SPDX-License-Identifier: GPL-3.0-or-later

#include "services/video/video_playlist.h"

#include "services/video/media_types.h"

#include <QDir>
#include <QFileInfo>

#include <algorithm>

namespace niratan::video {
namespace {

// Comparison form: a cleaned absolute local path; a non-local URL stays as its
// text.
QString standardized_path(const QUrl& url) {
    if (!url.isLocalFile()) {
        return url.toString();
    }
    return QDir::cleanPath(QFileInfo(url.toLocalFile()).absoluteFilePath());
}

}  // namespace

QList<QUrl> playlist_directory_urls(const QString& directoryPath) {
    QList<QUrl> urls;
    const QDir directory(directoryPath);
    // QDir::Files skips hidden entries; the listing order is unspecified.
    const QFileInfoList entries =
        directory.entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::NoSort);
    urls.reserve(entries.size());
    for (const QFileInfo& entry : entries) {
        urls.append(QUrl::fromLocalFile(entry.absoluteFilePath()));
    }
    return urls;
}

VideoPlaylist make_video_playlist(const QList<QUrl>& urls, const QUrl& currentUrl) {
    VideoPlaylist playlist;
    for (const QUrl& url : urls) {
        if (is_media_file(url.fileName())) {
            playlist.items.append(url);
        }
    }
    std::stable_sort(playlist.items.begin(), playlist.items.end(),
                     [](const QUrl& left, const QUrl& right) {
                         return localized_standard_compare(left.fileName(), right.fileName()) < 0;
                     });
    if (!currentUrl.isEmpty()) {
        const QString current = standardized_path(currentUrl);
        for (qsizetype index = 0; index < playlist.items.size(); ++index) {
            if (standardized_path(playlist.items.at(index)) == current) {
                playlist.currentIndex = static_cast<int>(index);
                break;
            }
        }
    }
    return playlist;
}

}  // namespace niratan::video
