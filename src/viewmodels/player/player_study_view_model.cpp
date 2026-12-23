// SPDX-License-Identifier: GPL-3.0-or-later

#include "player_study_view_model_state.h"

#include "services/player/mining_history_store.h"
#include "services/player/subtitle_document.h"
#include "services/player/video_study_search.h"

#include <QClipboard>
#include <QDateTime>
#include <QGuiApplication>
#include <QUuid>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <tuple>

namespace niratan::viewmodels {
namespace {

using player::MiningHistoryItem;

constexpr double kFoundationEpoch = 978307200.0;
constexpr int kWindowSize = 80;
constexpr int kWindowExtension = 40;

// Format names as the mining history stores them.
QString subtitle_format_value(player::SubtitleFormat format) {
    switch (format) {
        case player::SubtitleFormat::srt:
            return QStringLiteral("srt");
        case player::SubtitleFormat::web_vtt:
            return QStringLiteral("webVTT");
        case player::SubtitleFormat::ass:
            return QStringLiteral("ass");
        case player::SubtitleFormat::ssa:
            return QStringLiteral("ssa");
    }
    return {};
}

QList<Cue> cues_from_document(const player::SubtitleDocument& document) {
    QList<Cue> cues;
    cues.reserve(document.cues.size());
    for (const auto& cue : document.cues) {
        cues.append({cue.start_time, cue.end_time, cue.text});
    }
    return cues;
}

QUrl local_url(const std::string& path) {
    return QUrl::fromLocalFile(QString::fromStdString(path));
}

// The normalisation the resolver reports, so two spellings of one file compare
// equal. A pathless probe makes the resolver return the standardized current
// video without this layer touching the filesystem.
QString standardized_video_path(const QString& path) {
    if (path.isEmpty()) {
        return {};
    }
    MiningHistoryItem probe;
    const qsizetype slash = path.lastIndexOf(QLatin1Char('/'));
    probe.video_file_name = (slash < 0 ? path : path.mid(slash + 1)).toStdString();
    const player::MiningHistoryNavigationResolution resolution =
        player::resolve_mining_history_navigation(probe, path, 0.0);
    if (resolution.status == player::MiningHistoryNavigationStatus::ready) {
        return resolution.destination.media.path;
    }
    return QUrl::fromLocalFile(path).adjusted(QUrl::NormalizePathSegments).toLocalFile();
}

// Newest first, filtered by the trimmed history query against subtitle text or
// video title, then grouped into consecutive runs of the same title. Rows carry
// the match ranges into their own subtitle text.
QVariantList history_sections_from(const std::vector<MiningHistoryItem>& items,
                                   const QString& history_search) {
    const QString query = player::normalized_study_query(history_search);
    const QDateTime now = QDateTime::currentDateTime();
    struct Section {
        QString title;
        QVariantList rows;
    };
    QList<Section> grouped;
    for (auto item = items.crbegin(); item != items.crend(); ++item) {
        const QString text = QString::fromStdString(item->subtitle_text);
        const QString stored_title = QString::fromStdString(item->video_title);
        const QString title =
            stored_title.isEmpty() ? QString::fromStdString(item->video_file_name) : stored_title;
        if (!query.isEmpty() && !player::study_search_matches(text, query) &&
            !player::study_search_matches(stored_title, query)) {
            continue;
        }
        QVariantList highlights;
        if (!query.isEmpty()) {
            for (const player::StudySearchRange& range : player::study_search_ranges(text, query)) {
                highlights.append(QVariantMap{{QStringLiteral("start"), range.start},
                                              {QStringLiteral("length"), range.length}});
            }
        }
        const QVariantMap row{
            {QStringLiteral("id"), QString::fromStdString(item->id)},
            {QStringLiteral("text"), text},
            {QStringLiteral("highlights"), highlights},
            {QStringLiteral("start"), item->cue_start},
            {QStringLiteral("relativeDate"),
             player::mining_history_date_label(item->created_at, now)},
        };
        if (!grouped.isEmpty() && grouped.last().title == title) {
            grouped.last().rows.append(row);
        } else {
            grouped.append({title, {row}});
        }
    }
    QVariantList sections;
    sections.reserve(grouped.size());
    for (qsizetype i = 0; i < grouped.size(); ++i) {
        const Section& section = grouped.at(i);
        sections.append(QVariantMap{
            {QStringLiteral("id"), section.title + QLatin1Char('-') + QString::number(i)},
            {QStringLiteral("title"), section.title},
            {QStringLiteral("count"), section.rows.size()},
            {QStringLiteral("items"), section.rows},
        });
    }
    return sections;
}

}  // namespace

PlayerStudyViewModel::PlayerStudyViewModel(QObject* parent)
    : QObject(parent), state_(std::make_unique<State>()) {
    refreshHistory();
}

PlayerStudyViewModel::~PlayerStudyViewModel() = default;

QVariantList PlayerStudyViewModel::transcript() const {
    return state_->transcript;
}
QVariantList PlayerStudyViewModel::primary_cues() const {
    QVariantList rows;
    rows.reserve(state_->cues.size());
    for (const Cue& cue : state_->cues) {
        rows.append(
            QVariantMap{{QStringLiteral("start"), cue.start}, {QStringLiteral("end"), cue.end}});
    }
    return rows;
}
QString PlayerStudyViewModel::transcript_error() const {
    return state_->transcript_error;
}
double PlayerStudyViewModel::adjusted_time() const {
    return state_->position - state_->delay;
}
int PlayerStudyViewModel::current_row() const {
    return state_->current;
}
int PlayerStudyViewModel::current_visible_row() const {
    const auto begin = state_->filtered.cbegin() + state_->first;
    const auto end = state_->filtered.cbegin() + state_->last;
    const auto match = std::lower_bound(begin, end, state_->focus);
    return match != end && *match == state_->focus ? int(match - begin) : -1;
}
QString PlayerStudyViewModel::search() const {
    return state_->search;
}
bool PlayerStudyViewModel::search_active() const {
    return !player::normalized_study_query(state_->search).isEmpty();
}
int PlayerStudyViewModel::search_match_count() const {
    return search_active() ? int(state_->filtered.size()) : 0;
}
bool PlayerStudyViewModel::can_show_earlier() const {
    return state_->first > 0;
}
bool PlayerStudyViewModel::can_show_later() const {
    return state_->last < state_->filtered.size();
}
QVariantList PlayerStudyViewModel::history() const {
    return state_->history;
}
QString PlayerStudyViewModel::history_search() const {
    return state_->history_search;
}
bool PlayerStudyViewModel::history_search_active() const {
    return !player::normalized_study_query(state_->history_search).isEmpty();
}
QVariantList PlayerStudyViewModel::history_sections() const {
    return state_->history_sections;
}
void PlayerStudyViewModel::set_history_search(const QString& query) {
    if (state_->history_search == query) {
        return;
    }
    state_->history_search = query;
    emit historySearchChanged();
    QVariantList sections = history_sections_from(state_->snapshot.items, query);
    if (state_->history_sections != sections) {
        state_->history_sections = std::move(sections);
        emit historySectionsChanged();
    }
}
QVariantList PlayerStudyViewModel::chapters() const {
    return state_->chapters;
}
int PlayerStudyViewModel::current_chapter() const {
    return state_->current_chapter;
}
double PlayerStudyViewModel::current_chapter_progress() const {
    const int index = state_->current_chapter;
    if (index < 0 || index >= state_->chapters.size()) {
        return -1.0;
    }
    const QVariantMap chapter = state_->chapters.at(index).toMap();
    const double start = chapter.value(QStringLiteral("start")).toDouble();
    double end = -1.0;
    for (const QVariant& entry : state_->chapters) {
        const double candidate = entry.toMap().value(QStringLiteral("start")).toDouble();
        if (candidate > start && (end < 0.0 || candidate < end)) {
            end = candidate;
        }
    }
    if (end < 0.0) {
        const double duration = chapter.value(QStringLiteral("duration")).toDouble();
        if (duration > 0.0) {
            end = start + duration;
        }
    }
    if (end <= start) {
        return -1.0;
    }
    return std::clamp((state_->position - start) / (end - start), 0.0, 1.0);
}
QString PlayerStudyViewModel::last_mining_notice() const {
    return state_->notice;
}
int PlayerStudyViewModel::history_limit() const {
    return state_->snapshot.limit;
}
bool PlayerStudyViewModel::can_mine() const {
    return state_->can_mine;
}

void PlayerStudyViewModel::set_search(const QString& query) {
    if (state_->search == query) {
        return;
    }
    state_->search = query;
    if (!search_active()) {
        // Clearing the query resumes following; the rebuild recenters it.
        state_->following = true;
    }
    rebuild_filter();
    emit searchChanged();
}

void PlayerStudyViewModel::set_chapters(const QVariantList& chapters) {
    if (state_->chapters != chapters) {
        state_->chapters = chapters;
        emit chaptersChanged();
        update_current();
    }
}

void PlayerStudyViewModel::setTracks(const QVariantList& tracks) {
    state_->track.clear();
    for (const QVariant& entry : tracks) {
        const auto track = entry.toMap();
        if (track.value(QStringLiteral("type")).toString() == QStringLiteral("sub") &&
            track.value(QStringLiteral("isSelected")).toBool()) {
            state_->track = track;
            break;
        }
    }
}

void PlayerStudyViewModel::setSubtitlesVisible(bool visible) {
    state_->visible = visible;
    update_can_mine();
}

void PlayerStudyViewModel::setVideo(const QUrl& video) {
    state_->ready = false;
    state_->video = video.isLocalFile() ? local_url(video.toLocalFile().toStdString()) : video;
    if (state_->pending_jump &&
        standardized_video_path(state_->pending_jump->media.path) !=
            standardized_video_path(state_->video.isLocalFile() ? state_->video.toLocalFile()
                                                                : QString{})) {
        state_->pending_jump.reset();
    }
    const double previous_time = adjusted_time();
    state_->position = 0.0;
    if (previous_time != adjusted_time()) {
        emit adjustedTimeChanged();
    }
    updateNativeCue({}, -1.0, -1.0);
    setSubtitleDocument({}, {}, false);
    set_notice({});
    refreshHistory();
}

void PlayerStudyViewModel::setPlaybackReady(bool ready) {
    if (state_->ready == ready) {
        return;
    }
    state_->ready = ready;
    update_can_mine();
    if (ready) {
        complete_jump();
    }
}

void PlayerStudyViewModel::updatePlayback(double position, double subtitleDelay) {
    const double previous_time = adjusted_time();
    state_->position = position;
    state_->delay = subtitleDelay;
    if (previous_time != adjusted_time()) {
        emit adjustedTimeChanged();
    }
    update_current();
}

void PlayerStudyViewModel::updateNativeCue(const QString& text, double start, double end) {
    state_->native = {start, end, text.trimmed()};
    update_can_mine();
}

void PlayerStudyViewModel::setSubtitleDocument(const QUrl& file, const QByteArray& bytes,
                                               bool readable) {
    state_->subtitle_file = file;
    if (!file.isEmpty()) {
        set_notice({});
    }
    state_->subtitle_format.clear();
    state_->transcript_error.clear();
    state_->cues.clear();
    if (!file.isEmpty()) {
        if (!readable) {
            state_->transcript_error = tr("Could not read the subtitle file.");
        } else {
            // The source path's extension decides the format, so no hint is passed.
            const auto parsed = player::parse_subtitle_document(bytes, file);
            if (parsed.document) {
                state_->cues = cues_from_document(*parsed.document);
                state_->subtitle_format = subtitle_format_value(parsed.document->format);
            } else if (parsed.error == player::SubtitleParseError::unsupported_format) {
                state_->transcript_error =
                    tr("This subtitle format is not supported for transcripts.");
            } else {
                state_->transcript_error = tr("No readable cues were found in this subtitle file.");
            }
        }
    }
    publish_transcript();
}

void PlayerStudyViewModel::setEmbeddedTranscript(const QByteArray& bytes, const QString& error) {
    if (!state_->subtitle_file.isEmpty()) {
        return;
    }
    state_->transcript_error = error;
    state_->cues.clear();
    if (!bytes.isEmpty()) {
        const auto parsed =
            player::parse_subtitle_document(bytes, QUrl{}, player::SubtitleFormat::srt);
        if (parsed.document) {
            state_->cues = cues_from_document(*parsed.document);
        } else {
            state_->transcript_error =
                tr("No readable cues were found in the embedded subtitle track.");
        }
    }
    publish_transcript();
}

void PlayerStudyViewModel::publish_transcript() {
    std::ranges::stable_sort(state_->cues, [](const Cue& lhs, const Cue& rhs) {
        return std::tie(lhs.start, lhs.end) < std::tie(rhs.start, rhs.end);
    });
    state_->end_prefix.clear();
    state_->end_prefix.reserve(state_->cues.size());
    double latest = -1.0;
    for (const Cue& cue : std::as_const(state_->cues)) {
        latest = std::max(latest, cue.end);
        state_->end_prefix.append(latest);
    }
    player::SubtitleDocument document;
    document.source = state_->subtitle_file;
    document.cues.reserve(state_->cues.size());
    for (qsizetype i = 0; i < state_->cues.size(); ++i) {
        const Cue& cue = state_->cues[i];
        document.cues.append({QString::number(i), cue.start, cue.end, cue.text});
    }
    state_->alignment_store.emplace(std::move(document));
    update_alignment_availability();
    const int current = state_->active_row(adjusted_time());
    if (std::exchange(state_->current, current) != current)
        emit currentRowChanged();
    // A new transcript resumes following before its window is published.
    state_->following = true;
    rebuild_filter();
    update_can_mine();
    emit transcriptDocumentChanged();
}

void PlayerStudyViewModel::rebuild_filter() {
    state_->filtered.clear();
    const bool searching = search_active();
    for (qsizetype i = 0; i < state_->cues.size(); ++i) {
        if (!searching || player::study_search_matches(state_->cues[i].text, state_->search)) {
            state_->filtered.append(int(i));
        }
    }
    state_->focus = state_->nearest_row(adjusted_time());
    if (searching) {
        // Every match at once, in transcript order, with no paging.
        state_->first = 0;
        state_->last = int(state_->filtered.size());
        publish_window();
        return;
    }
    reset_window(state_->focus);
}

void PlayerStudyViewModel::reset_window(int focus) {
    const int count = int(state_->filtered.size());
    if (count == 0) {
        state_->first = state_->last = 0;
    } else {
        focus = std::clamp(focus, 0, count - 1);
        state_->last = std::min(count, std::max(0, focus - kWindowSize / 2) + kWindowSize);
        state_->first = std::max(0, state_->last - kWindowSize);
    }
    publish_window();
}

void PlayerStudyViewModel::publish_window() {
    const bool searching = search_active();
    QVariantList rows;
    rows.reserve(state_->last - state_->first);
    for (int i = state_->first; i < state_->last; ++i) {
        const int index = state_->filtered[i];
        const Cue& cue = state_->cues[index];
        QVariantList highlights;
        if (searching) {
            for (const auto& range : player::study_search_ranges(cue.text, state_->search)) {
                highlights.append(QVariantMap{{QStringLiteral("start"), int(range.start)},
                                              {QStringLiteral("length"), int(range.length)}});
            }
        }
        rows.append(QVariantMap{{QStringLiteral("index"), index},
                                {QStringLiteral("start"), cue.start},
                                {QStringLiteral("end"), cue.end},
                                {QStringLiteral("text"), cue.text},
                                {QStringLiteral("highlights"), highlights}});
    }
    state_->transcript = std::move(rows);
    emit transcriptChanged();
    emit currentVisibleRowChanged();
}

void PlayerStudyViewModel::showEarlier() {
    state_->first = std::max(0, state_->first - kWindowExtension);
    publish_window();
}

void PlayerStudyViewModel::showLater() {
    state_->last = std::min(int(state_->filtered.size()), state_->last + kWindowExtension);
    publish_window();
}

void PlayerStudyViewModel::setTranscriptFollowing(bool following) {
    state_->following = following;
    if (following && !search_active() && state_->focus >= 0 &&
        (state_->focus < state_->first || state_->focus >= state_->last)) {
        reset_window(state_->focus);
    }
}

void PlayerStudyViewModel::update_current() {
    const int current = state_->active_row(adjusted_time());
    if (std::exchange(state_->current, current) != current)
        emit currentRowChanged();
    const int focus = state_->nearest_row(adjusted_time());
    if (state_->focus != focus) {
        state_->focus = focus;
        if (state_->following && !search_active() &&
            (focus < state_->first || focus >= state_->last ||
             (state_->first > 0 && focus < state_->first + kWindowSize / 4) ||
             (can_show_later() && focus >= state_->last - kWindowSize / 4))) {
            reset_window(focus);
        } else {
            emit currentVisibleRowChanged();
        }
    }

    int chapter = -1;
    double latest = -std::numeric_limits<double>::infinity();
    for (qsizetype i = 0; i < state_->chapters.size(); ++i) {
        const double start = state_->chapters[i].toMap().value(QStringLiteral("start")).toDouble();
        if (start <= state_->position && start > latest) {
            chapter = int(i);
            latest = start;
        }
    }
    if (state_->current_chapter != chapter) {
        state_->current_chapter = chapter;
        emit currentChapterChanged();
    }
    const double progress = current_chapter_progress();
    if (state_->chapter_progress != progress) {
        state_->chapter_progress = progress;
        emit currentChapterProgressChanged();
    }
    update_alignment_availability();
    update_can_mine();
}

void PlayerStudyViewModel::seekToRow(int index) {
    if (state_->ready && index >= 0 && index < state_->cues.size()) {
        emit seekRequested(std::max(0.0, state_->cues[index].start + state_->delay));
    }
}

void PlayerStudyViewModel::playChapter(int index) {
    if (state_->ready && index >= 0 && index < state_->chapters.size()) {
        emit chapterRequested(state_->chapters[index].toMap().value(QStringLiteral("id")).toInt());
    }
}

void PlayerStudyViewModel::update_can_mine() {
    // Mining uses every cue covering adjusted time, so an ended overlapping row
    // must not hide an earlier cue that still runs (SubtitleCueStore.cues_at).
    // Subtitle visibility is not consulted: hiding the overlay keeps the loaded
    // document and its cues mineable.
    const bool has_active_cue =
        state_->alignment_store && !state_->alignment_store->cues_at(adjusted_time()).isEmpty();
    const bool can_mine = state_->ready && state_->snapshot.limit > 0 && !state_->video.isEmpty() &&
        (state_->cues.isEmpty() ? !state_->native.text.isEmpty() && state_->native.start >= 0.0
                                : has_active_cue);
    if (state_->can_mine != can_mine) {
        state_->can_mine = can_mine;
        emit canMineChanged();
    }
}

void PlayerStudyViewModel::mineCurrentSubtitle() {
    refreshHistory();
    if (!state_->can_mine) {
        set_notice(state_->snapshot.limit == 0 ? tr("Mining history is disabled.")
                                               : tr("No current subtitle."));
        return;
    }
    QList<Cue> active;
    if (!state_->cues.isEmpty()) {
        const double time = adjusted_time();
        for (qsizetype i = state_->first_after(time) - state_->cues.cbegin();
             i > 0 && state_->end_prefix[i - 1] >= time;) {
            --i;
            if (state_->cues[i].end >= time) {
                active.append(state_->cues[i]);
            }
        }
        std::ranges::sort(active, [](const Cue& lhs, const Cue& rhs) {
            return std::tie(lhs.start, lhs.end, lhs.text) < std::tie(rhs.start, rhs.end, rhs.text);
        });
    } else {
        Cue cue = state_->native;
        // Older mpv builds and some tracks omit the end time. Use the fallback
        // duration without inventing a start.
        if (cue.end < cue.start) {
            cue.end = cue.start + 10.0;
        }
        active.append(cue);
    }
    if (active.isEmpty()) {
        set_notice(tr("No current subtitle."));
        return;
    }

    MiningHistoryItem item;
    item.id = QUuid::createUuid().toString(QUuid::WithoutBraces).toUpper().toStdString();
    item.created_at = QDateTime::currentMSecsSinceEpoch() / 1000.0 - kFoundationEpoch;
    // The title drops the extension but keeps a name with no dot and a name whose
    // only dot is its first character.
    const QString video_name = state_->video.fileName();
    const qsizetype dot = video_name.lastIndexOf(QLatin1Char('.'));
    item.video_file_name = (dot > 0 ? video_name.left(dot) : video_name).toStdString();
    item.video_title = item.video_file_name;
    if (state_->video.isLocalFile()) {
        item.video_path = state_->video.toLocalFile().toStdString();
    }
    if (!state_->subtitle_file.isEmpty()) {
        item.subtitle_source_name = state_->subtitle_file.fileName().toStdString();
        item.subtitle_source_path = state_->subtitle_file.toLocalFile().toStdString();
        if (!state_->subtitle_format.isEmpty()) {
            item.subtitle_format = state_->subtitle_format.toStdString();
        }
    } else {
        item.subtitle_source_name = state_->video.fileName().toStdString();
        item.subtitle_format = "embedded";
        const auto id = state_->track.value(QStringLiteral("id"));
        if (id.isValid()) {
            item.embedded_subtitle_track_id = id.toInt();
        }
    }
    item.cue_start = active.front().start;
    item.cue_end = active.front().end;
    QStringList lines;
    for (const Cue& cue : std::as_const(active)) {
        item.cue_start = std::min(item.cue_start, cue.start);
        item.cue_end = std::max(item.cue_end, cue.end);
        lines.append(cue.text);
    }
    item.subtitle_text = lines.join(QLatin1Char('\n')).toStdString();
    if (!state_->history_store.add(item, state_->snapshot.limit)) {
        set_notice(tr("Could not save the subtitle to mining history."));
        return;
    }
    refreshHistory();
    set_notice(tr("Subtitle added to mining history."));
}

void PlayerStudyViewModel::jumpToHistory(const QString& id) {
    const auto item = state_->find_item(id);
    if (item == state_->snapshot.items.cend()) {
        return;
    }
    // A remote video cannot be reopened from history.
    if (item->remote_video_identity) {
        set_notice(tr("This remote video cannot be reopened from history."));
        return;
    }
    const QString current = state_->video.isLocalFile() ? state_->video.toLocalFile() : QString{};
    const player::MiningHistoryNavigationResolution resolution =
        player::resolve_mining_history_navigation(*item, current, state_->delay);
    switch (resolution.status) {
        case player::MiningHistoryNavigationStatus::missing_video:
            set_notice(
                tr("The saved video file is no longer available. Open it again to continue."));
            return;
        case player::MiningHistoryNavigationStatus::missing_subtitle:
            set_notice(
                tr("The saved subtitle file is no longer available. Open it again to continue."));
            return;
        case player::MiningHistoryNavigationStatus::legacy_source_unavailable:
            set_notice(tr("Open the matching video before using this older Mining History item."));
            return;
        case player::MiningHistoryNavigationStatus::ready:
            break;
    }

    state_->pending_jump = resolution.destination;
    set_notice({});
    const QUrl target = QUrl::fromLocalFile(resolution.destination.media.path);
    if (standardized_video_path(resolution.destination.media.path) !=
        standardized_video_path(current)) {
        emit videoRequested(target);
    } else {
        complete_jump();
    }
}

void PlayerStudyViewModel::complete_jump() {
    if (!state_->pending_jump) {
        return;
    }
    const player::MiningHistoryDestination destination = std::move(*state_->pending_jump);
    state_->pending_jump.reset();
    const QUrl subtitle =
        destination.subtitle_path ? QUrl::fromLocalFile(*destination.subtitle_path) : QUrl{};
    emit historySubtitleRequested(subtitle, destination.embedded_subtitle_track_id.value_or(-1),
                                  destination.seek_time);
}

void PlayerStudyViewModel::copyHistory(const QString& id) const {
    const auto item = state_->find_item(id);
    if (item != state_->snapshot.items.cend()) {
        if (auto* clipboard = QGuiApplication::clipboard()) {
            clipboard->setText(QString::fromStdString(item->subtitle_text));
        }
    }
}

void PlayerStudyViewModel::removeHistory(const QString& id) {
    const auto item = state_->find_item(id);
    if (item == state_->snapshot.items.cend() || !state_->history_store.remove(id.toStdString())) {
        set_notice(tr("Could not delete the saved subtitle."));
        return;
    }
    state_->removed_history.push_back(*item);
    refreshHistory();
    set_notice({});
    emit removedHistoryChanged();
}

void PlayerStudyViewModel::undoRemoveHistory() {
    auto& removed = state_->removed_history;
    while (!removed.empty() && state_->history_store.add(removed.back(), state_->snapshot.limit)) {
        removed.pop_back();
    }
    set_notice(removed.empty() ? QString() : tr("Could not bring back the saved subtitle."));
    refreshHistory();
    emit removedHistoryChanged();
}

void PlayerStudyViewModel::finishRemoveHistory() {
    if (!std::exchange(state_->removed_history, {}).empty()) {
        emit removedHistoryChanged();
    }
}

int PlayerStudyViewModel::removed_history_count() const {
    return static_cast<int>(state_->removed_history.size());
}

void PlayerStudyViewModel::clearHistory() {
    if (!state_->history_store.clear()) {
        set_notice(tr("Could not clear mining history."));
    } else {
        finishRemoveHistory();
        refreshHistory();
        set_notice({});
    }
}

void PlayerStudyViewModel::refreshHistory() {
    auto snapshot = state_->history_store.load_snapshot();
    QVariantList history;
    const auto now = QDateTime::currentDateTime();
    for (auto item = snapshot.items.crbegin(); item != snapshot.items.crend(); ++item) {
        history.append(QVariantMap{
            {QStringLiteral("id"), QString::fromStdString(item->id)},
            {QStringLiteral("text"), QString::fromStdString(item->subtitle_text)},
            {QStringLiteral("videoTitle"), QString::fromStdString(item->video_title)},
            {QStringLiteral("start"), item->cue_start},
            {QStringLiteral("relativeDate"),
             player::mining_history_date_label(item->created_at, now)},
        });
    }
    const bool changed = state_->snapshot.limit != snapshot.limit || state_->history != history;
    state_->snapshot = std::move(snapshot);
    QVariantList sections = history_sections_from(state_->snapshot.items, state_->history_search);
    const bool sections_changed = state_->history_sections != sections;
    if (changed) {
        state_->history = std::move(history);
        emit historyChanged();
    }
    if (sections_changed) {
        state_->history_sections = std::move(sections);
        emit historySectionsChanged();
    }
    update_can_mine();
}

void PlayerStudyViewModel::reportSubtitleLoadFailure() {
    set_notice(tr("Could not load the subtitle file."));
}

void PlayerStudyViewModel::set_notice(const QString& notice) {
    if (state_->notice != notice) {
        state_->notice = notice;
        emit lastMiningNoticeChanged();
    }
}

}  // namespace niratan::viewmodels
