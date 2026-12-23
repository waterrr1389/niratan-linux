// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>
#include <QStringList>

#include "services/subtitles/sidecar_name.h"

namespace niratan::subtitles {

// The name of a subtitle a video already has in one of `folders` (see
// subtitle_folders) in a language, a two-letter code; empty when there is none.
// A file whose name states no language counts as Japanese when its text holds
// kana, and as English when it holds several of the words English is full of. One with only forced
// lines or signs does not count.
//
// `listed` keeps what the folders hold between calls for videos of one season.
QString existing_subtitle(const QString& video_path, const QString& language,
                          const QStringList& folders, SidecarFolders& listed);

}  // namespace niratan::subtitles
