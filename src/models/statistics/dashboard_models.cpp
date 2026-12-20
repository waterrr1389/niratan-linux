// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/statistics/dashboard_models.h"

#include <QDate>
#include <QDateTime>
#include <QString>
#include <QTimeZone>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "models/statistics/dashboard_models_internal.h"

namespace niratan::statistics {
namespace {

double target_ratio_of(const StatisticsTargetSettings& settings, int characters,
                       double reading_time) {
    switch (settings.daily_target_type) {
        case DailyTargetType::characters:
            if (settings.daily_character_target <= 0) {
                return 0.0;
            }
            return static_cast<double>(characters) /
                static_cast<double>(settings.daily_character_target);
        case DailyTargetType::duration: {
            const double target_seconds =
                static_cast<double>(settings.daily_duration_target_minutes) * 60.0;
            if (target_seconds <= 0.0) {
                return 0.0;
            }
            return reading_time / target_seconds;
        }
    }
    return 0.0;
}

std::optional<QDate> parse_day(std::string_view key) {
    const QDate day =
        QDate::fromString(QString::fromStdString(std::string(key)), QStringLiteral("yyyy-MM-dd"));
    if (!day.isValid()) {
        return std::nullopt;
    }
    return day;
}

std::vector<StatisticsBookDayRow> deduplicate_rows(const std::vector<StatisticsBookDayRow>& rows) {
    std::vector<StatisticsBookDayRow> unique;
    std::map<std::string, std::size_t, std::less<>> positions;
    for (const StatisticsBookDayRow& row : rows) {
        const auto [position, inserted] = positions.try_emplace(row.date_key, unique.size());
        if (inserted) {
            unique.push_back(row);
        } else if (row.last_modified > unique[position->second].last_modified) {
            unique[position->second] = row;
        }
    }
    return unique;
}

}  // namespace

namespace detail {

bool is_speed_sample(int characters, double reading_time) {
    return characters > 0 && reading_time >= minimum_speed_sample_seconds;
}

namespace {

void append_speed_samples(const StatisticsDayAggregate& day, std::vector<SpeedSample>& samples) {
    if (day.book_contributions.empty()) {
        if (is_speed_sample(day.characters, day.reading_time)) {
            samples.push_back({static_cast<double>(day.characters), day.reading_time});
        }
        return;
    }
    for (const StatisticsBookContribution& contribution : day.book_contributions) {
        if (is_speed_sample(contribution.characters, contribution.reading_time)) {
            samples.push_back(
                {static_cast<double>(contribution.characters), contribution.reading_time});
        }
    }
}

}  // namespace

std::optional<int> speed_of_samples(const std::vector<SpeedSample>& samples) {
    if (samples.empty()) {
        return std::nullopt;
    }
    double characters = 0.0;
    double time = 0.0;
    for (const SpeedSample& sample : samples) {
        characters += sample.characters;
        time += sample.time;
    }
    return static_cast<int>(std::llround(characters / time * 3600.0));
}

std::optional<int> weighted_speed(const std::vector<const StatisticsDayAggregate*>& days) {
    std::vector<SpeedSample> samples;
    for (const StatisticsDayAggregate* day : days) {
        append_speed_samples(*day, samples);
    }
    return speed_of_samples(samples);
}

std::map<QDate, const StatisticsDayAggregate*>
index_days(const std::vector<StatisticsDayAggregate>& days) {
    std::map<QDate, const StatisticsDayAggregate*> index;
    for (const StatisticsDayAggregate& day : days) {
        if (day.date.isValid()) {
            index.try_emplace(day.date, &day);
        }
    }
    return index;
}

QDate month_start(QDate day) {
    return QDate(day.year(), day.month(), 1);
}

}  // namespace detail

using detail::index_days;
using detail::month_start;
using detail::weighted_speed;

namespace {

bool week_met(const std::map<QDate, const StatisticsDayAggregate*>& index, QDate week_start,
              const StatisticsTargetSettings& settings) {
    int met_days = 0;
    for (int offset = 0; offset < 7; ++offset) {
        const auto position = index.find(week_start.addDays(offset));
        if (position != index.end() &&
            target_ratio_of(settings, position->second->characters,
                            position->second->reading_time) >= 1.0) {
            ++met_days;
        }
    }
    return met_days >= settings.weekly_target_days;
}

}  // namespace

int StatisticsDayAggregate::active_book_count() const {
    return static_cast<int>(
        std::ranges::count_if(book_contributions, [](const StatisticsBookContribution& item) {
            return item.characters > 0 || item.reading_time > 0;
        }));
}

double StatisticsDayAggregate::target_ratio(const StatisticsTargetSettings& settings) const {
    return target_ratio_of(settings, characters, reading_time);
}

StatisticsDashboardSnapshot build_snapshot(const std::vector<StatisticsBookSnapshotInput>& books) {
    std::map<QDate, std::vector<StatisticsBookContribution>> contributions_by_date;
    StatisticsDashboardSnapshot snapshot;

    for (const StatisticsBookSnapshotInput& book : books) {
        StatisticsBookRecord record;
        record.id = book.id;
        record.title = book.title;
        record.cover_path = book.cover_path;
        record.total_characters = book.total_characters;
        snapshot.books.push_back(std::move(record));

        for (const StatisticsBookDayRow& row : deduplicate_rows(book.rows)) {
            if (!(row.characters > 0 || row.reading_time > 0)) {
                continue;
            }
            const std::optional<QDate> day = parse_day(row.date_key);
            if (!day.has_value()) {
                continue;
            }
            StatisticsBookContribution contribution;
            contribution.book_id = book.id;
            contribution.title = book.title;
            contribution.cover_path = book.cover_path;
            contribution.characters = row.characters;
            contribution.reading_time = row.reading_time;
            contributions_by_date[*day].push_back(std::move(contribution));
        }
    }

    std::ranges::sort(snapshot.books,
                      [](const StatisticsBookRecord& left, const StatisticsBookRecord& right) {
                          if (left.title != right.title) {
                              return left.title < right.title;
                          }
                          return left.id < right.id;
                      });

    for (auto& [date, contributions] : contributions_by_date) {
        StatisticsDayAggregate aggregate;
        aggregate.date = date;
        std::ranges::sort(
            contributions,
            [](const StatisticsBookContribution& left, const StatisticsBookContribution& right) {
                if (left.title != right.title) {
                    return left.title < right.title;
                }
                return left.book_id < right.book_id;
            });
        for (const StatisticsBookContribution& contribution : contributions) {
            aggregate.characters += contribution.characters;
            aggregate.reading_time += contribution.reading_time;
        }
        aggregate.book_contributions = std::move(contributions);
        snapshot.days.push_back(std::move(aggregate));
    }

    return snapshot;
}

bool StatisticsDateRange::contains(QDate day) const {
    return day >= start && day <= end;
}

QDate StatisticsDateRange::coerce(QDate day) const {
    if (day < start) {
        return start;
    }
    if (day > end) {
        return end;
    }
    return day;
}

int StatisticsDateRange::day_count() const {
    if (!start.isValid() || !end.isValid() || end < start) {
        return 0;
    }
    return static_cast<int>(start.daysTo(end)) + 1;
}

StatisticsDateRange StatisticsDateRange::recent_year(QDate today) {
    const QDate one_year_ago = today.addYears(-1);
    return {one_year_ago.addDays(1), today};
}

StatisticsDateRange StatisticsDateRange::monday_week(QDate day) {
    const QDate start = monday_start_of_week(day);
    return {start, start.addDays(6)};
}

QDate monday_start_of_week(QDate day) {
    return day.addDays(1 - day.dayOfWeek());
}

StatisticsDateRange selected_range(StatisticsRangeMode mode, QDate anchor,
                                   const StatisticsDateRange& window) {
    const QDate coerced = window.coerce(anchor);
    StatisticsDateRange unclipped;
    switch (mode) {
        case StatisticsRangeMode::year:
            unclipped = window;
            break;
        case StatisticsRangeMode::month: {
            const QDate start = month_start(coerced);
            unclipped = {start, start.addMonths(1).addDays(-1)};
            break;
        }
        case StatisticsRangeMode::week:
            unclipped = StatisticsDateRange::monday_week(coerced);
            break;
        case StatisticsRangeMode::day:
            unclipped = {coerced, coerced};
            break;
    }
    return {std::max(unclipped.start, window.start), std::min(unclipped.end, window.end)};
}

QDate local_day(const QDateTime& instant, int reset_minutes, const QTimeZone& zone) {
    return reporting_day(instant.toTimeZone(zone), reset_minutes);
}

std::optional<int> weighted_speed_per_hour(const std::vector<StatisticsDayAggregate>& days) {
    std::vector<const StatisticsDayAggregate*> pointers;
    pointers.reserve(days.size());
    for (const StatisticsDayAggregate& day : days) {
        pointers.push_back(&day);
    }
    return weighted_speed(pointers);
}

int daily_goal_streak(const std::vector<StatisticsDayAggregate>& days, QDate today,
                      const StatisticsTargetSettings& settings) {
    const std::map<QDate, const StatisticsDayAggregate*> index = index_days(days);
    QDate cursor = today;
    const auto today_position = index.find(today);
    const double today_ratio = today_position == index.end()
        ? 0.0
        : target_ratio_of(settings, today_position->second->characters,
                          today_position->second->reading_time);
    if (today_ratio < 1.0) {
        cursor = cursor.addDays(-1);
    }

    int streak = 0;
    while (true) {
        const auto position = index.find(cursor);
        if (position == index.end() ||
            target_ratio_of(settings, position->second->characters,
                            position->second->reading_time) < 1.0) {
            break;
        }
        ++streak;
        cursor = cursor.addDays(-1);
    }
    return streak;
}

int weekly_goal_streak(const std::vector<StatisticsDayAggregate>& days, QDate today,
                       const StatisticsTargetSettings& settings) {
    if (settings.weekly_target_days < 1) {
        return 0;
    }
    const std::map<QDate, const StatisticsDayAggregate*> index = index_days(days);
    QDate week_start = monday_start_of_week(today);
    if (!week_met(index, week_start, settings)) {
        week_start = week_start.addDays(-7);
    }

    int streak = 0;
    while (week_met(index, week_start, settings)) {
        ++streak;
        week_start = week_start.addDays(-7);
    }
    return streak;
}

StatisticsTodaySummary today_summary(const std::vector<StatisticsDayAggregate>& days, QDate today,
                                     const StatisticsTargetSettings& settings) {
    StatisticsTodaySummary summary;
    summary.date = today;
    const std::map<QDate, const StatisticsDayAggregate*> index = index_days(days);
    const auto position = index.find(today);
    if (position != index.end()) {
        summary.characters = position->second->characters;
        summary.reading_time = position->second->reading_time;
        summary.average_speed_per_hour = weighted_speed({position->second});
    }
    summary.target_percent = target_percent(settings, summary.characters, summary.reading_time);
    summary.daily_streak_days = daily_goal_streak(days, today, settings);
    return summary;
}

StatisticsWeekSummary week_summary(const std::vector<StatisticsDayAggregate>& days, QDate today,
                                   const StatisticsTargetSettings& settings) {
    StatisticsWeekSummary summary;
    summary.range = StatisticsDateRange::monday_week(today);
    summary.elapsed_days =
        std::clamp(static_cast<int>(summary.range.start.daysTo(today)) + 1, 1, 7);
    summary.target_days = settings.weekly_target_days;

    const std::map<QDate, const StatisticsDayAggregate*> index = index_days(days);
    std::vector<const StatisticsDayAggregate*> present;
    for (int offset = 0; offset < 7; ++offset) {
        const QDate date = summary.range.start.addDays(offset);
        const auto position = index.find(date);
        const StatisticsDayAggregate* day = position == index.end() ? nullptr : position->second;
        const bool is_future = date > today;
        const double ratio =
            day == nullptr ? 0.0 : target_ratio_of(settings, day->characters, day->reading_time);
        if (day != nullptr) {
            summary.characters += day->characters;
            summary.reading_time += day->reading_time;
            present.push_back(day);
            if (ratio >= 1.0) {
                ++summary.met_target_days;
            }
        }

        StatisticsWeekDaySummary day_summary;
        day_summary.date = date;
        day_summary.is_today = date == today;
        day_summary.is_future = is_future;
        if (day != nullptr && !is_future) {
            day_summary.percent = target_percent(settings, day->characters, day->reading_time);
        }
        day_summary.met_target = !is_future && ratio >= 1.0;
        summary.days.push_back(day_summary);
    }

    summary.average_speed_per_hour = weighted_speed(present);
    summary.daily_streak_days = daily_goal_streak(days, today, settings);
    summary.weekly_streak_weeks = weekly_goal_streak(days, today, settings);
    summary.average_characters_per_elapsed_day = static_cast<int>(std::llround(
        static_cast<double>(summary.characters) / static_cast<double>(summary.elapsed_days)));
    summary.average_reading_time_per_elapsed_day =
        summary.reading_time / static_cast<double>(summary.elapsed_days);
    return summary;
}

StatisticsRangeSummary range_summary(const std::vector<StatisticsDayAggregate>& days,
                                     const StatisticsDateRange& range,
                                     const StatisticsTargetSettings& settings) {
    StatisticsRangeSummary summary;
    const std::map<QDate, const StatisticsDayAggregate*> index = index_days(days);
    std::vector<const StatisticsDayAggregate*> present;
    for (QDate date = range.start; date <= range.end; date = date.addDays(1)) {
        const auto position = index.find(date);
        if (position == index.end()) {
            continue;
        }
        const StatisticsDayAggregate* day = position->second;
        summary.characters += day->characters;
        summary.reading_time += day->reading_time;
        present.push_back(day);
        if (target_ratio_of(settings, day->characters, day->reading_time) >= 1.0) {
            ++summary.target_days;
        }
    }
    summary.average_speed_per_hour = weighted_speed(present);
    if (range.day_count() == 1) {
        summary.target_progress_percent =
            target_percent(settings, summary.characters, summary.reading_time);
    }
    return summary;
}

}  // namespace niratan::statistics
