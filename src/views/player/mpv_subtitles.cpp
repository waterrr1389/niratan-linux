// SPDX-License-Identifier: GPL-3.0-or-later

#include "mpv_item.h"

#include <QFileInfo>

#include <algorithm>
#include <cmath>

#include "services/profiles/profile_repository.h"

namespace {

constexpr auto kRestoreGenerationProperty = "niratanSubtitleRestoreGeneration";
constexpr double kMaxSecondaryDelaySeconds = 60.0;

QList<QVariantMap> subtitle_tracks(const QVariantList& tracks) {
    QList<QVariantMap> result;
    for (const auto& entry : tracks) {
        const auto track = entry.toMap();
        if (track.value(QStringLiteral("type")).toString() == QStringLiteral("sub")) {
            result.append(track);
        }
    }
    return result;
}

int track_id(const QVariantMap& track) {
    return track.value(QStringLiteral("id")).toInt();
}

std::optional<QString> track_text(const QVariantMap& track, const QString& key) {
    const QString value = track.value(key).toString();
    return value.isEmpty() ? std::nullopt : std::optional(value);
}

niratan::player::VideoTrackType video_track_type(const QString& type) {
    if (type == QStringLiteral("audio")) {
        return niratan::player::VideoTrackType::audio;
    }
    if (type == QStringLiteral("sub")) {
        return niratan::player::VideoTrackType::subtitle;
    }
    return niratan::player::VideoTrackType::video;
}

niratan::player::SubtitleTrackIdentity identity(const QVariantMap& track) {
    const int id = track_id(track);
    const int index = track.value(QStringLiteral("ffIndex"), -1).toInt();
    auto title = track.value(QStringLiteral("title")).toString();
    if (title.isEmpty()) {
        // Untitled tracks are named by type and ID.
        title = QStringLiteral("Sub %1").arg(id);
    }
    return {id, index >= 0 ? std::optional(index) : std::nullopt, title,
            track.value(QStringLiteral("language")).toString(),
            track.value(QStringLiteral("codec")).toString()};
}

}  // namespace

QList<niratan::player::VideoTrack> MpvItem::video_tracks() const {
    QList<niratan::player::VideoTrack> result;
    for (const auto& entry : tracks_) {
        const auto track = entry.toMap();
        std::optional<int> index;
        if (track.contains(QStringLiteral("ffIndex"))) {
            index = track.value(QStringLiteral("ffIndex")).toInt();
        }
        result.append({track_id(track),
                       video_track_type(track.value(QStringLiteral("type")).toString()),
                       track.value(QStringLiteral("title")).toString(),
                       track_text(track, QStringLiteral("language")),
                       track_text(track, QStringLiteral("codec")), index,
                       track_text(track, QStringLiteral("externalFilename")),
                       track.value(QStringLiteral("isImage")).toBool(),
                       track.value(QStringLiteral("isSelected")).toBool(),
                       track.value(QStringLiteral("isForced")).toBool()});
    }
    return result;
}

void MpvItem::reset_subtitle_selection_state() {
    subtitle_restore_pending_ = false;
    embedded_subtitle_default_.invalidate();
    set_property("sid", QStringLiteral("no"));
}

void MpvItem::refresh_tracks_and_embedded_default() {
    refresh_tracks();
    if (file_ready_) {
        restore_subtitle_selection();
    }
    apply_pending_embedded_subtitle_default();
    // After the primary, so a remembered secondary never takes its track.
    restore_secondary_subtitle();
}

// Off keeps the loaded embedded transcript, like the external document;
// another selected track clears it, and unloading or replacing the video
// clears it explicitly.
void MpvItem::update_selected_subtitle(int sid) {
    const bool turning_off = sid <= 0;
    selected_subtitle_id_ = sid;
    if (!turning_off) {
        cancel_transcript();
        emit embeddedTranscriptChanged({}, {});
    }
}

void MpvItem::apply_pending_embedded_subtitle_default() {
    if (!embedded_subtitle_default_.awaiting()) {
        return;
    }
    const auto activation = embedded_subtitle_default_.apply_if_ready(
        file_ready_ && !tracks_dirty_, video_tracks(), !subtitle_document_.isEmpty(),
        QString::fromStdString(niratan::profiles::active_language()));
    if (!activation) {
        return;
    }
    const auto tracks = subtitle_tracks(tracks_);
    const auto track = std::ranges::find(tracks, activation->track_id, track_id);
    if (track != tracks.end()) {
        select_subtitle_track_with_transcript(*track, false);
    }
}

void MpvItem::remember_subtitle_selection(const niratan::player::SubtitleSelection& selection) {
    if (video_settings_.value("videoRememberPlaybackPosition").toBool()) {
        playback_history_.save_subtitle_selection(local_video_path_, selection);
    }
}

bool MpvItem::loadExternalSubtitle(const QUrl& file) {
    return load_external_subtitle(file, true);
}

bool MpvItem::load_external_subtitle(const QUrl& file, bool remember) {
    if (handle_ == nullptr || !file.isLocalFile() || file.toLocalFile().isEmpty()) {
        return false;
    }
    subtitle_restore_pending_ = false;
    embedded_subtitle_default_.invalidate();
    const QString absolute_path = QFileInfo(file.toLocalFile()).absoluteFilePath();
    if (file_ready_) {
        refresh_tracks();
    }
    const auto existing = niratan::player::existing_external_subtitle_track_id(
        QUrl::fromLocalFile(absolute_path), video_tracks());
    if (existing) {
        // mpv's sub-auto may already own the sidecar; select that track
        // instead of adding a second one.
        release_secondary_for_primary(*existing);
        set_property("sid", *existing);
    } else {
        const QByteArray path = absolute_path.toUtf8();
        const char* args[] = {"sub-add", path.constData(), "select", nullptr};
        if (mpv_command(handle_, args) < 0) {
            return false;
        }
    }
    last_subtitle_id_ = static_cast<int>(get_double("sid", -1.0));
    setSubtitlesVisible(true);
    tracks_dirty_ = true;
    if (file_ready_) {
        refresh_tracks();
    }
    set_subtitle_cue({}, -1.0, -1.0);
    if (remember) {
        if (const auto bytes = niratan::player::read_subtitle_document(absolute_path)) {
            const auto path = niratan::player::primary_subtitle_selection_path(
                QUrl::fromLocalFile(absolute_path), *bytes);
            if (path) {
                remember_subtitle_selection(path->toLocalFile());
            }
        }
    }
    return true;
}

void MpvItem::selectSubtitleTrack(int id) {
    select_subtitle_track(id, true);
}

void MpvItem::select_subtitle_track(int id, bool remember) {
    subtitle_restore_pending_ = false;
    embedded_subtitle_default_.invalidate();
    if (id <= 0) {
        return;
    }
    release_secondary_for_primary(id);
    set_property("sid", id);
    setSubtitlesVisible(true);
    if (file_ready_) {
        refresh_tracks();
    }
    set_subtitle_cue({}, -1.0, -1.0);
    if (selected_subtitle_id_ != id) {
        return;
    }
    last_subtitle_id_ = id;
    if (!remember) {
        return;
    }
    const auto tracks = subtitle_tracks(tracks_);
    const auto track = std::ranges::find(tracks, id, track_id);
    if (track == tracks.end()) {
        return;
    }
    if (!subtitle_document_.isEmpty()) {
        remember_subtitle_selection(QFileInfo(subtitle_document_.toLocalFile()).absoluteFilePath());
    } else if (!track->value(QStringLiteral("isExternal")).toBool()) {
        remember_subtitle_selection(identity(*track));
    }
}

void MpvItem::select_subtitle_track_with_transcript(const QVariantMap& track, bool remember) {
    const int id = track_id(track);
    select_subtitle_track(id, remember);
    if (selected_subtitle_id_ == id && !track.value(QStringLiteral("isExternal")).toBool() &&
        !track.value(QStringLiteral("isImage")).toBool()) {
        extractTranscript();
    }
}

void MpvItem::disableSubtitles() {
    disable_subtitles(true);
}

void MpvItem::disable_subtitles(bool remember) {
    // An Off keeps the loaded primary document and its transcript, so
    // refresh_tracks keeps it while no subtitle track is selected.
    subtitle_restore_pending_ = false;
    embedded_subtitle_default_.invalidate();
    if (selected_subtitle_id_ > 0) {
        last_subtitle_id_ = selected_subtitle_id_;
    }
    set_property("sid", QStringLiteral("no"));
    setSubtitlesVisible(false);
    if (file_ready_) {
        refresh_tracks();
    }
    set_subtitle_cue({}, -1.0, -1.0);
    if (remember) {
        remember_subtitle_selection(std::monostate{});
    }
}

int MpvItem::cycleSubtitles() {
    const auto tracks = subtitle_tracks(tracks_);
    if (!file_ready_ || tracks.isEmpty()) {
        return -1;
    }
    auto next = tracks.begin();
    if (subtitles_visible_) {
        const auto selected = std::ranges::find(tracks, selected_subtitle_id_, track_id);
        if (selected != tracks.end()) {
            next = selected + 1;
            if (next == tracks.end()) {
                disableSubtitles();
                return 0;
            }
        }
    } else {
        const auto previous = std::ranges::find(tracks, last_subtitle_id_, track_id);
        // Off stands between the last track and the first.
        if (previous != tracks.end() &&
            (selected_subtitle_id_ > 0 || previous + 1 != tracks.end())) {
            next = previous;
        }
    }
    select_subtitle_track_with_transcript(*next, true);
    return selected_subtitle_id_ == track_id(*next) ? selected_subtitle_id_ : -1;
}

bool MpvItem::select_last_subtitle() {
    const auto tracks = subtitle_tracks(tracks_);
    if (!file_ready_ || tracks.isEmpty()) {
        return false;
    }
    const auto last = std::ranges::find(tracks, last_subtitle_id_, track_id);
    const QVariantMap& track = last != tracks.end() ? *last : tracks.first();
    select_subtitle_track_with_transcript(track, true);
    return selected_subtitle_id_ == track_id(track);
}

void MpvItem::restore_subtitle_selection() {
    if (!file_ready_ || local_video_path_.isEmpty()) {
        return;
    }
    const quint64 restored_generation = property(kRestoreGenerationProperty).toULongLong();
    if (!subtitle_restore_pending_ && restored_generation == load_generation_) {
        return;
    }
    setProperty(kRestoreGenerationProperty, load_generation_);
    if (video_settings_.value("videoRememberPlaybackPosition").toBool()) {
        if (const auto saved = playback_history_.subtitle_selection(local_video_path_)) {
            const auto resolution = niratan::player::resolve_subtitle_restore(
                *saved, video_tracks(), file_ready_ && !tracks_dirty_);
            switch (resolution.kind) {
                case niratan::player::SubtitleRestoreKind::off:
                    disable_subtitles(false);
                    return;
                case niratan::player::SubtitleRestoreKind::external:
                    if (!load_external_subtitle(resolution.external, false)) {
                        emit subtitleLoadFailed();
                    }
                    return;
                case niratan::player::SubtitleRestoreKind::embedded_track: {
                    const auto tracks = subtitle_tracks(tracks_);
                    const auto track = std::ranges::find(tracks, resolution.track_id, track_id);
                    if (track != tracks.end()) {
                        select_subtitle_track_with_transcript(*track, false);
                    }
                    return;
                }
                case niratan::player::SubtitleRestoreKind::waiting_for_tracks:
                    subtitle_restore_pending_ = true;
                    return;
                case niratan::player::SubtitleRestoreKind::unavailable:
                    break;
            }
        }
    }

    const auto plan = niratan::player::plan_subtitle_first_open(
        QUrl::fromLocalFile(local_video_path_),
        QString::fromStdString(niratan::profiles::active_language()));
    if (plan.sidecar) {
        if (!load_external_subtitle(*plan.sidecar, true)) {
            emit subtitleLoadFailed();
        }
        return;
    }
    embedded_subtitle_default_.wait_for_tracks();
    apply_pending_embedded_subtitle_default();
}

// The secondary subtitle: mpv draws secondary-sid; the rules are in
// mpv_item.h.
int MpvItem::secondarySubtitleId() const {
    return secondary_subtitle_id_;
}

qreal MpvItem::secondarySubtitleDelay() const {
    return secondary_subtitle_delay_;
}

void MpvItem::setSecondarySubtitleDelay(qreal delay) {
    if (!std::isfinite(delay)) {
        return;
    }
    const qreal clamped = std::clamp(delay, -kMaxSecondaryDelaySeconds, kMaxSecondaryDelaySeconds);
    if (secondary_subtitle_delay_ == clamped) {
        return;
    }
    secondary_subtitle_delay_ = clamped;
    set_property("secondary-sub-delay", static_cast<double>(clamped));
    emit secondarySubtitleDelayChanged();
}

void MpvItem::apply_secondary_visibility() {
    set_property("secondary-sub-visibility",
                 video_settings_.value("videoSecondarySubtitleVisible").toBool(true));
}

void MpvItem::reset_secondary_subtitle() {
    set_property("secondary-sid", QStringLiteral("no"));
    set_property("secondary-sub-delay", 0.0);
    if (secondary_subtitle_delay_ != 0.0) {
        secondary_subtitle_delay_ = 0.0;
        emit secondarySubtitleDelayChanged();
    }
    if (secondary_subtitle_id_ != 0) {
        secondary_subtitle_id_ = 0;
        emit secondarySubtitleChanged();
    }
}

void MpvItem::set_secondary_subtitle(int id) {
    if (id > 0) {
        set_property("secondary-sid", id);
    } else {
        set_property("secondary-sid", QStringLiteral("no"));
    }
    if (file_ready_) {
        refresh_tracks();
    }
}

void MpvItem::remember_secondary_subtitle(const niratan::player::SubtitleSelection& selection) {
    if (video_settings_.value("videoRememberPlaybackPosition").toBool() &&
        !local_video_path_.isEmpty()) {
        playback_history_.save_secondary_subtitle_selection(local_video_path_, selection);
    }
}

void MpvItem::release_secondary_for_primary(int id) {
    if (id <= 0 || id != secondary_subtitle_id_) {
        return;
    }
    set_secondary_subtitle(0);
    remember_secondary_subtitle(std::monostate{});
}

void MpvItem::selectSecondarySubtitleTrack(int id) {
    if (handle_ == nullptr || !file_ready_) {
        return;
    }
    if (id <= 0) {
        set_secondary_subtitle(0);
        remember_secondary_subtitle(std::monostate{});
        return;
    }
    const auto tracks = subtitle_tracks(tracks_);
    const auto track = std::ranges::find(tracks, id, track_id);
    if (track == tracks.end() || id == selected_subtitle_id_) {
        return;
    }
    set_secondary_subtitle(id);
    if (secondary_subtitle_id_ != id) {
        return;
    }
    const QString external = track->value(QStringLiteral("externalFilename")).toString();
    if (external.isEmpty()) {
        remember_secondary_subtitle(identity(*track));
    } else if (external.startsWith(QLatin1Char('/'))) {
        remember_secondary_subtitle(QFileInfo(external).absoluteFilePath());
    }
}

void MpvItem::loadSecondarySubtitle(const QUrl& file) {
    if (!load_secondary_subtitle(file, true)) {
        emit secondarySubtitleLoadFailed();
    }
}

bool MpvItem::load_secondary_subtitle(const QUrl& file, bool remember) {
    if (handle_ == nullptr || !file_ready_ || !file.isLocalFile() || file.toLocalFile().isEmpty()) {
        return false;
    }
    const QString path = QFileInfo(file.toLocalFile()).absoluteFilePath();
    if (!QFileInfo(path).isFile()) {
        return false;
    }
    const QUrl url = QUrl::fromLocalFile(path);
    refresh_tracks();
    auto existing = niratan::player::existing_external_subtitle_track_id(url, video_tracks());
    if (!existing) {
        // auto adds the track without making it the primary.
        const QByteArray utf8 = path.toUtf8();
        const char* args[] = {"sub-add", utf8.constData(), "auto", nullptr};
        if (mpv_command(handle_, args) < 0) {
            return false;
        }
        tracks_dirty_ = true;
        refresh_tracks();
        existing = niratan::player::existing_external_subtitle_track_id(url, video_tracks());
        if (!existing) {
            return false;
        }
    }
    if (*existing == selected_subtitle_id_) {
        // The primary already shows this file; mpv cannot show it twice.
        return true;
    }
    set_secondary_subtitle(*existing);
    if (secondary_subtitle_id_ != *existing) {
        return false;
    }
    if (remember) {
        remember_secondary_subtitle(path);
    }
    return true;
}

void MpvItem::restore_secondary_subtitle() {
    if (!file_ready_ || tracks_dirty_ || subtitle_restore_pending_ || local_video_path_.isEmpty() ||
        secondary_restored_generation_ == load_generation_) {
        return;
    }
    std::optional<niratan::player::SubtitleSelection> saved;
    if (video_settings_.value("videoRememberPlaybackPosition").toBool()) {
        saved = playback_history_.secondary_subtitle_selection(local_video_path_);
    }
    if (!saved) {
        secondary_restored_generation_ = load_generation_;
        return;
    }
    const auto resolution = niratan::player::resolve_subtitle_restore(*saved, video_tracks(), true);
    if (resolution.kind == niratan::player::SubtitleRestoreKind::waiting_for_tracks) {
        return;
    }
    secondary_restored_generation_ = load_generation_;
    if (resolution.kind == niratan::player::SubtitleRestoreKind::external) {
        load_secondary_subtitle(resolution.external, false);
    } else if (resolution.kind == niratan::player::SubtitleRestoreKind::embedded_track &&
               resolution.track_id != selected_subtitle_id_) {
        set_secondary_subtitle(resolution.track_id);
    }
}
