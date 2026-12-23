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

QString failure_text(const QString& site, remote::Failure failure) {
    using remote::Failure;
    switch (failure) {
        case Failure::unauthorized:
            return text("%1 did not accept the API key.").arg(site);
        case Failure::rate_limited:
            return text("%1 has had enough requests for now. Try again in a minute.").arg(site);
        case Failure::quota_used_up:
            return text("Today's %1 limit is used up. You can continue tomorrow; subtitles already "
                        "saved stay.")
                .arg(site);
        case Failure::needs_payment:
            return text("%1 offers this only with a paid plan.").arg(site);
        case Failure::not_found:
            return text("%1 no longer has this.").arg(site);
        case Failure::too_large:
            return text("The file is larger than a subtitle should be.");
        case Failure::unreachable:
            return text("%1 could not be reached.").arg(site);
        case Failure::unexpected:
            return text("%1 sent an answer this version does not understand.").arg(site);
        case Failure::none:
            break;
    }
    return {};
}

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

QString lesser_text(const subtitles::FileFacts& file) {
    switch (file.lesser) {
        case 0:
            return {};
        case 1:
            return text("For the hard of hearing");
        default:
            return text("Only some lines");
    }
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
