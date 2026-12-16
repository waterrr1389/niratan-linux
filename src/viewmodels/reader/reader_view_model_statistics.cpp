// SPDX-License-Identifier: GPL-3.0-or-later

#include "reader_view_model_state.h"

#include <QLocale>

#include <algorithm>
#include <cmath>

#include "models/statistics/reader_statistics.h"

namespace niratan::viewmodels {

namespace {

double clamp_progress(double progress) {
    return std::min(std::max(progress, 0.0), 1.0);
}

}  // namespace

int ReaderViewModel::statistics_today_characters() const {
    return state_->statistics_today_characters;
}

int ReaderViewModel::statistics_today_seconds() const {
    return state_->statistics_today_seconds;
}

int ReaderViewModel::statistics_session_speed() const {
    return state_->statistics_session_speed;
}

int ReaderViewModel::statistics_session_minutes() const {
    return state_->statistics_session_minutes;
}

bool ReaderViewModel::statistics_enabled() const {
    return state_->statistics_enabled;
}

bool ReaderViewModel::tracking() const {
    return state_->tracking;
}

QVariantMap ReaderViewModel::statistics_inspector() const {
    if (!state_->tracker || !state_->session)
        return {};
    const auto language = english_content() ? profiles::ContentLanguage::english
                                            : profiles::ContentLanguage::japanese;
    return statistics::reader_statistics_map(
        statistics::present_reader_statistics(
            state_->tracker->session_total(), state_->tracker->today_total(now_milliseconds()),
            state_->tracker->all_time_total(), language, state_->session->info().character_count,
            character_offset(), chapter_characters_remaining(), QLocale()),
        language);
}

void ReaderViewModel::toggleTracking() {
    if (!state_->tracker) {
        return;
    }
    const auto now = now_milliseconds();
    state_->tracker->toggle(now);
    if (state_->tracker->is_tracking()) {
        state_->tracker->reset_position(character_offset(), now);
    } else {
        save_statistics();
    }
    refresh_statistics(true);
}

void ReaderViewModel::tickTracking() {
    if (tracking()) {
        state_->tracker->flush(now_milliseconds());
        refresh_statistics(true);
    }
}

// NativeReaderView.updateProgress and onSaveBookmark with persistBookmark:
// the reported position becomes the bookmark and the reading position. Swift
// guards only a synced-bookmark restore here, and the page posts progress only
// after its own restore completes, so a pending chapter load does not drop a
// report.
void ReaderViewModel::updateChapterProgress(double progress) {
    if (!state_->session || !std::isfinite(progress)) {
        return;
    }
    const double clamped = clamp_progress(progress);
    if (std::abs(clamped - state_->chapter_progress) < 1e-6) {
        return;
    }
    state_->chapter_progress = clamped;
    if (state_->tracker) {
        // The tracker works on the book's global character offset, as
        // statisticsCharacterPosition does. Restores bypass this path.
        state_->tracker->update_position(
            state_->session->character_offset(state_->chapter_index, clamped), now_milliseconds());
    }
    emit progressChanged();
    persist_bookmark();
    refresh_statistics();
}

void ReaderViewModel::setReaderActive(bool active) {
    // NativeReaderView.reconcileStatisticsFocus: flushStats when the context
    // becomes inactive, but only from a session that was tracking and running.
    const bool was_tracking =
        state_->tracker && state_->tracker->is_tracking() && !state_->tracker->is_paused();
    state_->reader_active = active;
    if (state_->tracker) {
        state_->tracker->set_context_active(active, now_milliseconds());
    }
    if (!active && was_tracking) {
        save_statistics();
    }
    refresh_statistics();
}

void ReaderViewModel::start_tracking_on_navigation() {
    if (state_->tracker) {
        state_->tracker->on_manual_navigation(now_milliseconds());
        refresh_statistics();
    }
}

void ReaderViewModel::save_statistics() {
    if (!state_->tracker) {
        return;
    }
    // Credit elapsed time at the position whose bookmark was just persisted.
    const auto now = now_milliseconds();
    state_->tracker->flush(now);
    state_->tracker->save(now, state_->book.display_title());
}

void ReaderViewModel::refresh_statistics(bool notify) {
    statistics::ReadingTotal today;
    statistics::ReadingTotal session;
    if (state_->tracker) {
        today = state_->tracker->today_total(now_milliseconds());
        session = state_->tracker->session_total();
    }
    const std::int64_t today_characters = std::max<std::int64_t>(today.characters_read, 0);
    const int today_seconds = static_cast<int>(std::max(today.reading_time, 0.0));
    const int session_speed = session.reading_speed();
    const int session_minutes = static_cast<int>(std::max(session.reading_time, 0.0) / 60);
    const double session_seconds = std::max(session.reading_time, 0.0);
    const bool tracking = state_->tracker && state_->tracker->is_tracking();
    // statisticsString rounds to the nearest minute, so its text can change
    // while the truncated minutes stay the same.
    const auto shown_minutes = [](double seconds) { return std::nearbyint(seconds / 60.0); };
    if (!notify && state_->statistics_today_characters == today_characters &&
        state_->statistics_today_seconds == today_seconds &&
        state_->statistics_session_speed == session_speed &&
        state_->statistics_session_minutes == session_minutes && state_->tracking == tracking &&
        shown_minutes(state_->statistics_session_seconds) == shown_minutes(session_seconds)) {
        return;
    }
    state_->statistics_today_characters = today_characters;
    state_->statistics_today_seconds = today_seconds;
    state_->statistics_session_speed = session_speed;
    state_->statistics_session_minutes = session_minutes;
    state_->statistics_session_seconds = session_seconds;
    state_->tracking = tracking;
    emit statisticsChanged();
}

}  // namespace niratan::viewmodels
