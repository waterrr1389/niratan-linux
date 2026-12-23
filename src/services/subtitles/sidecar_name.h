// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>
#include <QStringList>

namespace niratan::subtitles {

// What the name of a subtitle beside a video says after the video's own name:
// ".ja", ".ja.2" or " ja".
struct SidecarName {
    // As in FileFacts.
    QStringList languages;
    // The highest was saved last (see subtitle_install.h).
    int copy = 1;
};

SidecarName sidecar_name(const QString& suffix);

}  // namespace niratan::subtitles
