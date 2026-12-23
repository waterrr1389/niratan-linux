// SPDX-License-Identifier: GPL-3.0-or-later

#include "subtitle_default.h"

#include "services/player/subtitle_document.h"
#include "services/subtitles/sidecar_name.h"

#include <QCollator>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>
#include <array>
#include <tuple>

namespace niratan::player {
namespace {

const std::array kSidecarExtensions{QStringLiteral("srt"), QStringLiteral("vtt"),
                                    QStringLiteral("ass"), QStringLiteral("ssa")};

QUrl standardized_local_url(const QString& path) {
    return QUrl::fromLocalFile(QDir::cleanPath(QFileInfo(path).absoluteFilePath()));
}

int extension_priority(const QString& extension) {
    const QString lower = extension.toLower();
    const auto found = std::ranges::find(kSidecarExtensions, lower);
    return found == kSidecarExtensions.end()
        ? int(kSidecarExtensions.size())
        : int(std::distance(kSidecarExtensions.begin(), found));
}

bool language_is(const std::optional<QString>& language, const QStringList& names,
                 const QString& prefix) {
    if (!language) {
        return false;
    }
    const QString lower = language->toLower();
    return names.contains(lower) || lower.startsWith(prefix);
}

bool is_for_hard_of_hearing(const VideoTrack& track) {
    static const QRegularExpression words(QStringLiteral(R"(\b(?:sdh|cc|hearing[\s-]?impaired)\b)"),
                                          QRegularExpression::CaseInsensitiveOption);
    return words.match(track.title).hasMatch();
}

bool is_partial(const VideoTrack& track) {
    const QString title = track.title.toLower();
    const std::array partial_titles{QStringLiteral("sign"), QStringLiteral("song"),
                                    QStringLiteral("forced"), QStringLiteral("看板"),
                                    QStringLiteral("歌詞")};
    return std::ranges::any_of(partial_titles,
                               [&title](const QString& value) { return title.contains(value); });
}

int subtitle_rank(const VideoTrack& track) {
    return (is_partial(track) ? 2 : 0) + (track.is_image ? 1 : 0);
}

QString cleaned_path(const QString& path) {
    const QString canonical = QFileInfo(path).canonicalFilePath();
    return canonical.isEmpty() ? QDir::cleanPath(QFileInfo(path).absoluteFilePath()) : canonical;
}

SubtitleTrackIdentity identity_of(const VideoTrack& track) {
    const QString title = track.title.isEmpty() && track.type == VideoTrackType::subtitle
        ? QStringLiteral("Sub %1").arg(track.id)
        : track.title;
    return {track.id, track.ff_index, title, track.language.value_or(QString{}),
            track.codec.value_or(QString{})};
}

QList<SubtitleTrackIdentity> embedded_identities(const QList<VideoTrack>& tracks) {
    QList<SubtitleTrackIdentity> identities;
    for (const auto& track : tracks) {
        if (track.type == VideoTrackType::subtitle) {
            identities.append(identity_of(track));
        }
    }
    return identities;
}

}  // namespace

std::optional<VideoTrack> preferred_embedded_subtitle_track(const QList<VideoTrack>& tracks,
                                                            const QString& language) {
    const auto best_of = [&tracks](auto speaks, auto rank) -> std::optional<VideoTrack> {
        std::optional<VideoTrack> best;
        for (const auto& track : tracks) {
            if (track.type == VideoTrackType::subtitle && !track.external_filename.has_value() &&
                speaks(track) && (!best || rank(track) < rank(*best))) {
                best = track;
            }
        }
        return best;
    };
    const auto japanese = best_of(&is_japanese_subtitle_track, &subtitle_rank);
    if (language != u"en") {
        return japanese;
    }
    const auto partial = [](const VideoTrack& track) {
        return is_partial(track) || track.forced ||
            track.title.contains(QStringLiteral("commentary"), Qt::CaseInsensitive);
    };
    const auto english = best_of(&is_english_subtitle_track, [&partial](const VideoTrack& track) {
        return std::tuple(partial(track), track.is_image, is_for_hard_of_hearing(track));
    });
    return english && (!japanese || !partial(*english)) ? english : japanese;
}

bool is_japanese_subtitle_track(const VideoTrack& track) {
    static const QStringList names{"ja", "jp", "jpn", "japanese"};
    const QString title = track.title.toLower();
    return language_is(track.language, names, QStringLiteral("ja-")) ||
        title.contains(QStringLiteral("日本語")) || title.contains(QStringLiteral("japanese"));
}

bool is_english_subtitle_track(const VideoTrack& track) {
    static const QStringList names{"en", "eng", "english"};
    if (track.language && !track.language->isEmpty() &&
        track.language->compare(QStringLiteral("und"), Qt::CaseInsensitive) != 0) {
        return language_is(track.language, names, QStringLiteral("en-"));
    }
    return track.title.contains(QStringLiteral("english"), Qt::CaseInsensitive);
}

std::optional<QUrl> best_subtitle_sidecar(const QUrl& media_url, const QString& language) {
    if (!media_url.isLocalFile() || media_url.toLocalFile().isEmpty()) {
        return std::nullopt;
    }
    const QFileInfo media(media_url.toLocalFile());
    const QDir directory(media.absolutePath());
    const QString stem = media.completeBaseName();

    QList<QFileInfo> wanted;
    int last_copy = 1;
    QList<QFileInfo> same_stem;
    QList<QFileInfo> others;
    QList<QFileInfo> forced;
    for (const auto& sidecar :
         subtitles::SidecarFolders().sidecars(media.absoluteFilePath(), media.absolutePath())) {
        const auto name = subtitles::sidecar_name(sidecar.suffix);
        if (sidecar.suffix.isEmpty()) {
            same_stem.append(sidecar.file);
        } else if (name.forced) {
            forced.append(sidecar.file);
        } else if (name.languages != QStringList{language}) {
            others.append(sidecar.file);
        } else if (name.copy >= last_copy) {
            // Only the copy saved last matters, whatever its format.
            if (name.copy > last_copy) {
                wanted.clear();
            }
            last_copy = name.copy;
            wanted.append(sidecar.file);
        }
    }
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    const auto by_priority_then_name = [&collator](const QFileInfo& left, const QFileInfo& right) {
        const int left_priority = extension_priority(left.suffix());
        const int right_priority = extension_priority(right.suffix());
        if (left_priority != right_priority) {
            return left_priority < right_priority;
        }
        return collator.compare(left.fileName(), right.fileName()) < 0;
    };
    const auto best = [&by_priority_then_name](const QList<QFileInfo>& files) {
        return standardized_local_url(
            std::ranges::min_element(files, by_priority_then_name)->filePath());
    };
    if (!wanted.isEmpty()) {
        return best(wanted);
    }
    // Asked for by name, so that a hidden video finds its own, and before any
    // spelling of the extension in capitals.
    for (const auto& extension : kSidecarExtensions) {
        const QString exact = directory.filePath(stem + QLatin1Char('.') + extension);
        if (QFileInfo::exists(exact)) {
            return standardized_local_url(exact);
        }
    }
    for (const auto* files : {&same_stem, &others, &forced}) {
        if (!files->isEmpty()) {
            return best(*files);
        }
    }
    return std::nullopt;
}

SubtitleFirstOpenPlan plan_subtitle_first_open(const QUrl& media_url, const QString& language) {
    SubtitleFirstOpenPlan plan;
    plan.sidecar = best_subtitle_sidecar(media_url, language);
    plan.wait_for_embedded_default = !plan.sidecar.has_value();
    return plan;
}

std::optional<QUrl> primary_subtitle_selection_path(const QUrl& file, const QByteArray& bytes) {
    if (!file.isLocalFile() || file.toLocalFile().isEmpty()) {
        return std::nullopt;
    }
    const auto parsed = parse_subtitle_document(bytes, file);
    if (!parsed.document) {
        return std::nullopt;
    }
    return standardized_local_url(file.toLocalFile());
}

SubtitleRestoreResolution resolve_subtitle_restore(const SubtitleSelection& selection,
                                                   const QList<VideoTrack>& tracks,
                                                   bool is_loaded) {
    if (std::holds_alternative<std::monostate>(selection)) {
        return {SubtitleRestoreKind::off, {}, 0};
    }
    if (const auto* path = std::get_if<QString>(&selection)) {
        if (QFileInfo::exists(*path)) {
            return {SubtitleRestoreKind::external, standardized_local_url(*path), 0};
        }
        return {SubtitleRestoreKind::unavailable, {}, 0};
    }

    const auto& saved = std::get<SubtitleTrackIdentity>(selection);
    if (!is_loaded) {
        return {SubtitleRestoreKind::waiting_for_tracks, {}, 0};
    }
    if (const auto id = matching_subtitle_track_id(saved, embedded_identities(tracks))) {
        return {SubtitleRestoreKind::embedded_track, {}, *id};
    }
    return {!tracks.isEmpty() ? SubtitleRestoreKind::unavailable
                              : SubtitleRestoreKind::waiting_for_tracks,
            {},
            0};
}

void EmbeddedSubtitleDefault::wait_for_tracks() {
    awaiting_ = true;
}

void EmbeddedSubtitleDefault::invalidate() {
    awaiting_ = false;
}

std::optional<EmbeddedSubtitleActivation>
EmbeddedSubtitleDefault::apply_if_ready(bool is_loaded, const QList<VideoTrack>& tracks,
                                        bool has_primary_document, const QString& language) {
    if (!awaiting_ || !is_loaded) {
        return std::nullopt;
    }
    awaiting_ = false;
    if (has_primary_document || std::ranges::any_of(tracks, [](const VideoTrack& track) {
            return track.type == VideoTrackType::subtitle && track.is_selected;
        })) {
        return std::nullopt;
    }
    const auto preferred = preferred_embedded_subtitle_track(tracks, language);
    if (!preferred) {
        return std::nullopt;
    }
    return EmbeddedSubtitleActivation{preferred->id, false, false, true};
}

std::optional<int> existing_external_subtitle_track_id(const QUrl& sidecar,
                                                       const QList<VideoTrack>& tracks) {
    if (!sidecar.isLocalFile() || sidecar.toLocalFile().isEmpty()) {
        return std::nullopt;
    }
    const QString target = cleaned_path(sidecar.toLocalFile());
    for (const auto& track : tracks) {
        if (track.type != VideoTrackType::subtitle || !track.external_filename ||
            track.external_filename->isEmpty() ||
            track.title == QStringLiteral("__niratan_internal_ass_effects__")) {
            continue;
        }
        if (track.id > 0 && cleaned_path(*track.external_filename) == target) {
            return track.id;
        }
    }
    return std::nullopt;
}

}  // namespace niratan::player
