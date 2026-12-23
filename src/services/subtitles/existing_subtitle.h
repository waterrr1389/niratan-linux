// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>
#include <QStringList>

namespace niratan::subtitles {

// The name of a subtitle a video already has in one of `folders` (see
// subtitle_folders) in a language, a two-letter code; empty when there is none.
// A file whose name states no language counts as Japanese when its text holds
// kana.
QString existing_subtitle(const QString& video_path, const QString& language,
                          const QStringList& folders);

}  // namespace niratan::subtitles
