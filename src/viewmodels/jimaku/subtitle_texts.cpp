// SPDX-License-Identifier: GPL-3.0-or-later

#include "subtitle_texts.h"

#include <QCoreApplication>
#include <QLocale>

namespace niratan::viewmodels {
namespace {

QString text(const char* source) {
    return QCoreApplication::translate("Subtitles", source);
}

}  // namespace

QString problem_text(subtitles::Problem problem) {
    using subtitles::Problem;
    switch (problem) {
        case Problem::not_a_subtitle:
            return text("This file holds no subtitles that can be read.");
        case Problem::unknown_encoding:
            return text("This file's text is stored in a way that cannot be read reliably.");
        case Problem::longer_than_video:
            return text("This subtitle runs far beyond the end of the video, so it belongs to "
                        "something else.");
        case Problem::not_saved:
            return text("The subtitle could not be saved.");
        case Problem::no_video:
            return text("The video is no longer there.");
        case Problem::none:
            break;
    }
    return {};
}

QString joined(QStringList parts) {
    parts.removeAll(QString());
    return parts.join(QStringLiteral(" · "));
}

QString language_text(const subtitles::FileFacts& file) {
    QStringList languages;
    for (const auto& code : file.languages) {
        languages.append(QLocale::languageToString(QLocale(code).language()));
    }
    return languages.isEmpty() ? text("Language not stated")
                               : languages.join(QStringLiteral(" + "));
}

QString numbering_text(const subtitles::FileFacts& file, const subtitles::Wanted& wanted) {
    QStringList parts;
    if (subtitles::of_another_season(file, wanted)) {
        parts.append(text("Season %1").arg(*file.season));
    }
    const auto& episodes = file.episodes;
    if (episodes && !episodes->single()) {
        parts.append(text("Episodes %1–%2").arg(episodes->first).arg(episodes->last));
    } else if (episodes && wanted.episode != episodes->first) {
        parts.append(text("Episode %1").arg(episodes->first));
    }
    return joined(parts);
}

}  // namespace niratan::viewmodels
