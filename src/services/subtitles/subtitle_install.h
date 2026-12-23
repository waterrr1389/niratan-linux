// SPDX-License-Identifier: GPL-3.0-or-later
//
// Checks a downloaded subtitle and saves it for a video.
//
// The file is "<video name>.<language>.<ext>", then "<video name>.<language>.2.<ext>"
// and so on. The number is new among the files of every format, so the highest
// one was saved last. A file that exists is never replaced; one that already
// holds the same bytes is the result. The bytes are written to a
// temporary file in the same folder that then takes the name, so no half
// written subtitle is ever found beside a video.

#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <filesystem>
#include <optional>

namespace niratan::subtitles {

enum class Problem {
    none,
    // No readable line with a time.
    not_a_subtitle,
    // Neither Unicode nor, without a doubt, what else the language is written in.
    unknown_encoding,
    // Runs far beyond the video's end, as the subtitle of something else does.
    longer_than_video,
    not_saved,
    // The video itself is gone. Only a run over several videos tells this.
    no_video,
};

struct CheckedSubtitle {
    Problem problem = Problem::none;
    // UTF-8.
    QByteArray bytes;
    // srt, ass, ssa or vtt; one of these words, never a part of `name`.
    QString extension;
    // Ends before half of the video.
    bool covers_little = false;
};

// `name` only tells the format. A duration of 0 is unknown. The language, a
// two-letter code, tells how to read text that is not Unicode.
CheckedSubtitle check_subtitle(const QByteArray& bytes, const QString& name, double video_duration,
                               const QString& language = QStringLiteral("ja"));

// Where a video's subtitles go, first choice first: beside the video, else
// <data root>/video_subtitles/<hash of its path>.
QStringList subtitle_folders(const QString& video_path, const std::filesystem::path& data_root);

struct Installed {
    Problem problem = Problem::none;
    QString path;
    bool beside_video = false;
};

// Uses the first of `folders` that takes the file.
Installed install_subtitle(const CheckedSubtitle& subtitle, const QString& video_path,
                           const QString& language, const QStringList& folders);

}  // namespace niratan::subtitles
