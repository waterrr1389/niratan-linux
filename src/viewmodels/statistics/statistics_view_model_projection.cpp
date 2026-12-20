// SPDX-License-Identifier: GPL-3.0-or-later
//
// StatisticsViewModel::project(): the dashboard snapshot projected into the
// QML values the page binds to. The properties, setters, loading and book
// details are in statistics_view_model.cpp.

#include "statistics_view_model.h"

#include <QDate>
#include <QString>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "models/statistics/dashboard_models.h"
#include "statistics_view_model_state.h"

namespace niratan::viewmodels {
namespace {

StatisticsRangeMode range_mode_of(int mode) {
    switch (mode) {
        case 1:
            return StatisticsRangeMode::month;
        case 2:
            return StatisticsRangeMode::week;
        case 3:
            return StatisticsRangeMode::day;
        default:
            return StatisticsRangeMode::year;
    }
}

StatisticsTrendGrain trend_grain_of(int grain) {
    switch (grain) {
        case 1:
            return StatisticsTrendGrain::week;
        case 2:
            return StatisticsTrendGrain::month;
        default:
            return StatisticsTrendGrain::day;
    }
}

// A missing optional speed or percent is -1 in the projections.
int optional_value(const std::optional<int>& value) {
    return value.value_or(-1);
}

QString date_key_text(QDate date) {
    return date.toString(QStringLiteral("yyyy-MM-dd"));
}

QString cover_url(const std::optional<std::string>& path) {
    return path.has_value() ? QUrl::fromLocalFile(QString::fromStdString(*path)).toString()
                            : QString();
}

}  // namespace

void StatisticsViewModel::project() {
    if (!state_->today.isValid()) {
        return;
    }

    const StatisticsDashboardSnapshot& snapshot = state_->snapshot;
    const StatisticsTargetSettings& settings = state_->settings;
    const StatisticsDateRange window = StatisticsDateRange::recent_year(state_->today);
    const StatisticsDateRange range =
        statistics::selected_range(range_mode_of(state_->range_mode), state_->anchor, window);
    state_->range_start = range.start;
    state_->range_end = range.end;

    const StatisticsTodaySummary today =
        statistics::today_summary(snapshot.days, state_->today, settings);
    state_->today_view = QVariantMap{
        {QStringLiteral("characters"), today.characters},
        {QStringLiteral("duration"), today.reading_time},
        {QStringLiteral("speed"), optional_value(today.average_speed_per_hour)},
        {QStringLiteral("targetPercent"), today.target_percent},
        {QStringLiteral("streak"), today.daily_streak_days},
    };

    const StatisticsWeekSummary week =
        statistics::week_summary(snapshot.days, state_->today, settings);
    QVariantList chips;
    chips.reserve(static_cast<qsizetype>(week.days.size()));
    for (const statistics::StatisticsWeekDaySummary& day : week.days) {
        chips.append(QVariantMap{
            {QStringLiteral("dateKey"), date_key_text(day.date)},
            {QStringLiteral("percent"), optional_value(day.percent)},
            {QStringLiteral("metTarget"), day.met_target},
            {QStringLiteral("isToday"), day.is_today},
            {QStringLiteral("isFuture"), day.is_future},
        });
    }
    state_->week_view = QVariantMap{
        {QStringLiteral("characters"), week.characters},
        {QStringLiteral("duration"), week.reading_time},
        {QStringLiteral("speed"), optional_value(week.average_speed_per_hour)},
        {QStringLiteral("metTargetDays"), week.met_target_days},
        {QStringLiteral("averageCharacters"), week.average_characters_per_elapsed_day},
        {QStringLiteral("days"), chips},
    };

    const StatisticsRangeSummary summary =
        statistics::range_summary(snapshot.days, range, settings);
    state_->range_view = QVariantMap{
        {QStringLiteral("characters"), summary.characters},
        {QStringLiteral("duration"), summary.reading_time},
        {QStringLiteral("speed"), optional_value(summary.average_speed_per_hour)},
        {QStringLiteral("targetDays"), summary.target_days},
        {QStringLiteral("targetProgressPercent"), summary.target_progress_percent},
    };

    const StatisticsSpeedSummary speeds = statistics::speed_summary(snapshot.days, range);
    state_->speed_view = QVariantMap{
        {QStringLiteral("weighted"), optional_value(speeds.weighted_average_speed_per_hour)},
        {QStringLiteral("typical"), optional_value(speeds.median_day_speed_per_hour)},
        {QStringLiteral("recent"), optional_value(speeds.recent_active_day_speed_per_hour)},
        {QStringLiteral("hasChange"), speeds.speed_change_percent.has_value()},
        {QStringLiteral("change"), speeds.speed_change_percent.value_or(0)},
        {QStringLiteral("bestDate"),
         speeds.best_day.has_value() ? date_key_text(speeds.best_day->date) : QString()},
        {QStringLiteral("bestSpeed"),
         speeds.best_day.has_value() ? speeds.best_day->speed_per_hour : -1},
        {QStringLiteral("worstDate"),
         speeds.worst_day.has_value() ? date_key_text(speeds.worst_day->date) : QString()},
        {QStringLiteral("worstSpeed"),
         speeds.worst_day.has_value() ? speeds.worst_day->speed_per_hour : -1},
    };

    std::map<QDate, int> characters_by_day;
    for (const StatisticsDayAggregate& day : snapshot.days) {
        characters_by_day.insert_or_assign(day.date, day.characters);
    }
    const int heat_max = statistics::calendar_heat_max_characters(snapshot.days);
    QVariantList calendar;
    for (QDate day = window.start; day <= window.end; day = day.addDays(1)) {
        const auto entry = characters_by_day.find(day);
        const int characters = entry == characters_by_day.end() ? 0 : entry->second;
        calendar.append(QVariantMap{
            {QStringLiteral("dateKey"), date_key_text(day)},
            {QStringLiteral("characters"), characters},
            {QStringLiteral("factor"), statistics::calendar_heat_factor(characters, heat_max)},
        });
    }
    state_->calendar_view = calendar;

    QVariantList trend;
    for (const StatisticsTrendPoint& point :
         statistics::trend_points(trend_grain_of(state_->grain), range, snapshot.days)) {
        QVariantList books;
        for (const auto& book : point.book_breakdown) {
            if (books.size() == 3) {
                break;
            }
            books.append(QVariantMap{
                {QStringLiteral("title"), QString::fromStdString(book.title)},
                {QStringLiteral("characters"), book.characters},
            });
        }
        trend.append(QVariantMap{
            {QStringLiteral("id"), QString::fromStdString(point.id)},
            {QStringLiteral("label"), QString::fromStdString(point.label)},
            {QStringLiteral("characters"), point.characters},
            {QStringLiteral("time"), point.reading_time},
            {QStringLiteral("speed"), optional_value(point.average_speed_per_hour)},
            {QStringLiteral("books"), books},
        });
    }
    state_->trend_view = trend;

    std::map<std::string, QString, std::less<>> book_covers;
    for (const statistics::StatisticsBookRecord& book : snapshot.books) {
        book_covers.insert_or_assign(book.id, cover_url(book.cover_path));
    }
    const auto metric = static_cast<StatisticsBookRankingMetric>(state_->ranking_metric);
    const std::vector<StatisticsBookRankingRow> rows =
        statistics::book_ranking_rows(snapshot.days, range, metric);
    state_->ranking_has_more = rows.size() > static_cast<std::size_t>(state_->ranking_limit);
    const int shown = std::min(static_cast<int>(rows.size()), state_->ranking_limit);
    QVariantList ranking;
    for (int index = 0; index < shown; ++index) {
        const StatisticsBookRankingRow& row = rows[static_cast<std::size_t>(index)];
        const auto cover = book_covers.find(row.id);
        double value = row.characters;
        if (metric == StatisticsBookRankingMetric::duration) {
            value = row.reading_time;
        } else if (metric == StatisticsBookRankingMetric::speed) {
            value = row.average_speed_per_hour.value_or(0);
        }
        ranking.append(QVariantMap{
            {QStringLiteral("id"), QString::fromStdString(row.id)},
            {QStringLiteral("value"), value},
            {QStringLiteral("title"), QString::fromStdString(row.title)},
            {QStringLiteral("cover"), cover == book_covers.end() ? QString() : cover->second},
            {QStringLiteral("characters"), row.characters},
            {QStringLiteral("time"), row.reading_time},
            {QStringLiteral("speed"), optional_value(row.average_speed_per_hour)},
        });
    }
    state_->ranking_view = ranking;

    QVariantList shelves;
    for (const StatisticsShelfComparisonRow& row :
         statistics::shelf_comparison_rows(snapshot.books, state_->shelves, snapshot.days, range,
                                           tr("Unshelved").toStdString())) {
        shelves.append(QVariantMap{
            {QStringLiteral("name"), QString::fromStdString(row.name)},
            {QStringLiteral("books"), row.book_count},
            {QStringLiteral("totalCharacters"), row.total_characters},
            {QStringLiteral("characters"), row.recorded_characters},
            {QStringLiteral("time"), row.reading_time},
            {QStringLiteral("speed"), optional_value(row.average_speed_per_hour)},
        });
    }
    state_->shelf_view = shelves;

    emit dataChanged();
}

}  // namespace niratan::viewmodels
