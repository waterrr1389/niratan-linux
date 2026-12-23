// SPDX-License-Identifier: GPL-3.0-or-later

#include "sidecar_name.h"

#include <QDir>
#include <QRegularExpression>

#include <algorithm>

#include "services/subtitles/subtitle_match.h"
#include "services/video/media_types.h"

namespace niratan::subtitles {
namespace {

// "Movie" begins "Movie.ja" and "Movie ja", but not "Movies".
bool begins(const QString& stem, const QString& name) {
    return name.startsWith(stem) &&
        (name.size() == stem.size() || name.at(stem.size()) == u'.' ||
         name.at(stem.size()) == u' ');
}

}  // namespace

SidecarName sidecar_name(const QString& suffix) {
    static const QRegularExpression separator(QStringLiteral(R"([\s.]+)"));
    static const QRegularExpression number(QStringLiteral(R"(^([2-9]|[1-9]\d)$)"));
    static const QStringList kinds{"cc", "sdh", "hi", "full", "default"};
    static const QStringList partial{"forced", "sign", "signs"};
    QStringList parts = suffix.split(separator, Qt::SkipEmptyParts);
    SidecarName result;
    if (parts.size() > 1 && number.match(parts.last()).hasMatch()) {
        result.copy = parts.takeLast().toInt();
    }
    result.forced = std::ranges::any_of(
        parts, [](const QString& part) { return partial.contains(part.toLower()); });
    while (!parts.isEmpty() &&
           (kinds.contains(parts.last().toLower()) || partial.contains(parts.last().toLower()))) {
        parts.removeLast();
    }
    if (!parts.isEmpty()) {
        // As the end of a file name, where a language is looked for.
        result.languages =
            facts_of(QStringLiteral("x.") + parts.last() + QStringLiteral(".srt")).languages;
    }
    if (result.languages.isEmpty()) {
        result.copy = 1;
    }
    return result;
}

QList<Sidecar> SidecarFolders::sidecars(const QString& video_path, const QString& folder) {
    auto listed = folders_.find(folder);
    if (listed == folders_.end()) {
        listed = folders_.insert(folder, Folder());
        const auto entries =
            QDir(folder).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const auto& entry : entries) {
            if (kind_of(entry.fileName()) == FileKind::text) {
                listed->subtitles.append(entry);
            } else if (video::is_media_file(entry.fileName())) {
                listed->videos.append(entry.completeBaseName());
            }
        }
    }
    const QString stem = QFileInfo(video_path).completeBaseName();
    QStringList longer;
    for (const auto& video : listed->videos) {
        if (video.size() > stem.size() && begins(stem, video)) {
            longer.append(video);
        }
    }
    QList<Sidecar> result;
    for (const auto& entry : listed->subtitles) {
        const QString name = entry.completeBaseName();
        if (begins(stem, name) && std::ranges::none_of(longer, [&name](const QString& video) {
                return begins(video, name);
            })) {
            result.append({.file = entry, .suffix = name.mid(stem.size())});
        }
    }
    return result;
}

}  // namespace niratan::subtitles
