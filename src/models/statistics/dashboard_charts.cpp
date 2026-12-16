// SPDX-License-Identifier: GPL-3.0-or-later
//
// The chart and table half of models/statistics/dashboard_models: trend
// points, the speed summary, book and shelf rankings and the calendar heat
// scale. The snapshot, date range, streak and summary functions live in
// dashboard_models.cpp; the helpers both halves use are declared in
// dashboard_models_internal.h.

#include "models/statistics/dashboard_models.h"

#include <QDate>
#include <QLatin1Char>
#include <QString>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "models/statistics/dashboard_models_internal.h"

namespace niratan::statistics {

using detail::index_days;
using detail::is_speed_sample;
using detail::month_start;
using detail::speed_of_samples;
using detail::SpeedSample;
using detail::weighted_speed;

namespace {

bool has_speed_sample(const StatisticsDayAggregate& day) {
    if (day.book_contributions.empty()) {
        return is_speed_sample(day.characters, day.reading_time);
    }
    return std::ranges::any_of(day.book_contributions, [](const StatisticsBookContribution& item) {
        return is_speed_sample(item.characters, item.reading_time);
    });
}

std::optional<int>
contribution_speed(const std::vector<const StatisticsBookContribution*>& contributions) {
    std::vector<SpeedSample> samples;
    for (const StatisticsBookContribution* contribution : contributions) {
        if (is_speed_sample(contribution->characters, contribution->reading_time)) {
            samples.push_back(
                {static_cast<double>(contribution->characters), contribution->reading_time});
        }
    }
    return speed_of_samples(samples);
}

std::optional<int> median(std::vector<int> values) {
    if (values.empty()) {
        return std::nullopt;
    }
    std::ranges::sort(values);
    const std::size_t middle = values.size() / 2;
    if (values.size() % 2 == 0) {
        return static_cast<int>(std::llround(
            (static_cast<double>(values[middle - 1]) + static_cast<double>(values[middle])) / 2.0));
    }
    return values[middle];
}

std::string day_id(QDate day) {
    return day.toString(QStringLiteral("yyyy-MM-dd")).toStdString();
}

std::string day_label(QDate day) {
    return QStringLiteral("%1/%2").arg(day.month()).arg(day.day()).toStdString();
}

std::string month_label(QDate day) {
    return day.toString(QStringLiteral("yyyy-MM")).toStdString();
}

std::string iso_week_label(QDate monday) {
    int year = 0;
    const int week = monday.weekNumber(&year);
    return QStringLiteral("%1-W%2")
        .arg(year, 4, 10, QLatin1Char('0'))
        .arg(week, 2, 10, QLatin1Char('0'))
        .toStdString();
}

StatisticsTrendPoint make_trend_point(const std::string& id, const std::string& label,
                                      const std::vector<const StatisticsDayAggregate*>& days) {
    StatisticsTrendPoint point;
    point.id = id;
    point.label = label;
    for (const StatisticsDayAggregate* day : days) {
        point.characters += day->characters;
        point.reading_time += day->reading_time;
    }
    point.average_speed_per_hour = weighted_speed(days);

    std::map<std::string, int, std::less<>> grouped;
    for (const StatisticsDayAggregate* day : days) {
        for (const StatisticsBookContribution& contribution : day->book_contributions) {
            if (contribution.characters > 0) {
                grouped[contribution.title] += contribution.characters;
            }
        }
    }
    std::vector<StatisticsTrendBookBreakdown> breakdown;
    breakdown.reserve(grouped.size());
    for (const auto& [title, characters] : grouped) {
        StatisticsTrendBookBreakdown row;
        row.title = title;
        row.characters = characters;
        breakdown.push_back(std::move(row));
    }
    std::ranges::sort(
        breakdown,
        [](const StatisticsTrendBookBreakdown& left, const StatisticsTrendBookBreakdown& right) {
            if (left.characters != right.characters) {
                return left.characters > right.characters;
            }
            return left.title < right.title;
        });
    if (breakdown.size() > 5) {
        breakdown.resize(5);
    }
    point.book_breakdown = std::move(breakdown);
    return point;
}

double ranking_value(const StatisticsBookRankingRow& row, StatisticsBookRankingMetric metric) {
    switch (metric) {
        case StatisticsBookRankingMetric::characters:
            return static_cast<double>(row.characters);
        case StatisticsBookRankingMetric::duration:
            return row.reading_time;
        case StatisticsBookRankingMetric::speed:
            return static_cast<double>(row.average_speed_per_hour.value_or(0));
    }
    return 0.0;
}

}  // namespace

std::optional<double> StatisticsTrendPoint::value(StatisticsTrendMetric metric) const {
    switch (metric) {
        case StatisticsTrendMetric::characters:
            return static_cast<double>(characters);
        case StatisticsTrendMetric::duration:
            return reading_time;
        case StatisticsTrendMetric::speed:
            if (average_speed_per_hour.has_value()) {
                return static_cast<double>(*average_speed_per_hour);
            }
            return std::nullopt;
    }
    return std::nullopt;
}

std::vector<StatisticsTrendPoint> trend_points(StatisticsTrendGrain grain,
                                               const StatisticsDateRange& range,
                                               const std::vector<StatisticsDayAggregate>& days) {
    std::vector<const StatisticsDayAggregate*> days_in_range;
    for (const StatisticsDayAggregate& day : days) {
        if (range.contains(day.date)) {
            days_in_range.push_back(&day);
        }
    }
    if (days_in_range.empty()) {
        return {};
    }
    std::ranges::sort(days_in_range,
                      [](const StatisticsDayAggregate* left, const StatisticsDayAggregate* right) {
                          return left->date < right->date;
                      });
    const QDate trend_start = days_in_range.front()->date;
    const QDate trend_end = days_in_range.back()->date;

    std::vector<StatisticsTrendPoint> points;
    switch (grain) {
        case StatisticsTrendGrain::day: {
            const std::map<QDate, const StatisticsDayAggregate*> index = index_days(days);
            for (QDate date = trend_start; date <= trend_end; date = date.addDays(1)) {
                std::vector<const StatisticsDayAggregate*> point_days;
                const auto position = index.find(date);
                if (position != index.end()) {
                    point_days.push_back(position->second);
                }
                points.push_back(make_trend_point(day_id(date), day_label(date), point_days));
            }
            break;
        }
        case StatisticsTrendGrain::week: {
            std::map<QDate, std::vector<const StatisticsDayAggregate*>> grouped;
            for (const StatisticsDayAggregate* day : days_in_range) {
                grouped[monday_start_of_week(day->date)].push_back(day);
            }
            for (QDate cursor = monday_start_of_week(trend_start); cursor <= trend_end;
                 cursor = cursor.addDays(7)) {
                const std::string label = iso_week_label(cursor);
                const auto position = grouped.find(cursor);
                if (position == grouped.end()) {
                    points.push_back(make_trend_point(label, label, {}));
                } else {
                    points.push_back(make_trend_point(label, label, position->second));
                }
            }
            break;
        }
        case StatisticsTrendGrain::month: {
            std::map<QDate, std::vector<const StatisticsDayAggregate*>> grouped;
            for (const StatisticsDayAggregate* day : days_in_range) {
                grouped[month_start(day->date)].push_back(day);
            }
            for (QDate cursor = month_start(trend_start), end = month_start(trend_end);
                 cursor <= end; cursor = cursor.addMonths(1)) {
                const std::string label = month_label(cursor);
                const auto position = grouped.find(cursor);
                if (position == grouped.end()) {
                    points.push_back(make_trend_point(label, label, {}));
                } else {
                    points.push_back(make_trend_point(label, label, position->second));
                }
            }
            break;
        }
    }
    return points;
}

StatisticsSpeedSummary speed_summary(const std::vector<StatisticsDayAggregate>& days,
                                     const StatisticsDateRange& range) {
    std::vector<const StatisticsDayAggregate*> active;
    for (const StatisticsDayAggregate& day : days) {
        if (range.contains(day.date) && has_speed_sample(day)) {
            active.push_back(&day);
        }
    }
    std::ranges::sort(active,
                      [](const StatisticsDayAggregate* left, const StatisticsDayAggregate* right) {
                          return left->date < right->date;
                      });

    StatisticsSpeedSummary summary;
    summary.weighted_average_speed_per_hour = weighted_speed(active);

    std::vector<int> day_speeds;
    day_speeds.reserve(active.size());
    for (const StatisticsDayAggregate* day : active) {
        day_speeds.push_back(weighted_speed({day}).value_or(0));
    }
    summary.median_day_speed_per_hour = median(day_speeds);

    if (active.size() > 7) {
        const std::vector<const StatisticsDayAggregate*> recent(active.end() - 7, active.end());
        summary.recent_active_day_speed_per_hour = weighted_speed(recent);
    } else {
        summary.recent_active_day_speed_per_hour = weighted_speed(active);
    }

    for (std::size_t index = 0; index < active.size(); ++index) {
        StatisticsSpeedDay speed_day;
        speed_day.date = active[index]->date;
        speed_day.speed_per_hour = day_speeds[index];
        if (!summary.best_day.has_value() ||
            speed_day.speed_per_hour > summary.best_day->speed_per_hour) {
            summary.best_day = speed_day;
        }
        if (!summary.worst_day.has_value() ||
            speed_day.speed_per_hour < summary.worst_day->speed_per_hour) {
            summary.worst_day = speed_day;
        }
    }

    if (active.size() >= 28) {
        const std::vector<const StatisticsDayAggregate*> early(active.begin(), active.begin() + 14);
        const std::vector<const StatisticsDayAggregate*> recent(active.end() - 14, active.end());
        const std::optional<int> early_speed = weighted_speed(early);
        const std::optional<int> recent_speed = weighted_speed(recent);
        if (early_speed.has_value() && recent_speed.has_value() && *early_speed > 0) {
            summary.speed_change_percent =
                static_cast<int>(std::llround((static_cast<double>(*recent_speed - *early_speed) /
                                               static_cast<double>(*early_speed)) *
                                              100.0));
        }
    }
    return summary;
}

std::vector<StatisticsBookRankingRow>
book_ranking_rows(const std::vector<StatisticsDayAggregate>& days, const StatisticsDateRange& range,
                  StatisticsBookRankingMetric metric) {
    std::map<std::string, std::vector<const StatisticsBookContribution*>, std::less<>> grouped;
    for (const StatisticsDayAggregate& day : days) {
        if (!range.contains(day.date)) {
            continue;
        }
        for (const StatisticsBookContribution& contribution : day.book_contributions) {
            if (contribution.characters > 0 || contribution.reading_time > 0) {
                grouped[contribution.book_id].push_back(&contribution);
            }
        }
    }

    std::vector<StatisticsBookRankingRow> rows;
    rows.reserve(grouped.size());
    for (const auto& [book_id, contributions] : grouped) {
        if (contributions.empty()) {
            continue;
        }
        StatisticsBookRankingRow row;
        row.id = book_id;
        row.title = contributions.front()->title;
        for (const StatisticsBookContribution* contribution : contributions) {
            row.characters += contribution->characters;
            row.reading_time += contribution->reading_time;
        }
        row.average_speed_per_hour = contribution_speed(contributions);
        if (ranking_value(row, metric) > 0.0) {
            rows.push_back(std::move(row));
        }
    }

    std::ranges::sort(
        rows,
        [metric](const StatisticsBookRankingRow& left, const StatisticsBookRankingRow& right) {
            const double left_value = ranking_value(left, metric);
            const double right_value = ranking_value(right, metric);
            if (left_value != right_value) {
                return left_value > right_value;
            }
            if (left.title != right.title) {
                return left.title < right.title;
            }
            return left.id < right.id;
        });
    return rows;
}

std::vector<StatisticsShelfComparisonRow>
shelf_comparison_rows(const std::vector<StatisticsBookRecord>& books,
                      const std::vector<niratan::books::BookShelf>& shelves,
                      const std::vector<StatisticsDayAggregate>& days,
                      const StatisticsDateRange& range, std::string_view unshelved_name) {
    std::set<std::string, std::less<>> known_ids;
    for (const StatisticsBookRecord& book : books) {
        known_ids.insert(book.id);
    }

    std::map<std::string, std::vector<const StatisticsBookContribution*>, std::less<>>
        contributions_by_book;
    for (const StatisticsDayAggregate& day : days) {
        if (!range.contains(day.date)) {
            continue;
        }
        for (const StatisticsBookContribution& contribution : day.book_contributions) {
            if (contribution.characters > 0 || contribution.reading_time > 0) {
                contributions_by_book[contribution.book_id].push_back(&contribution);
            }
        }
    }

    const auto build_row = [&books,
                            &contributions_by_book](const std::string& id, const std::string& name,
                                                    const std::set<std::string, std::less<>>& ids) {
        StatisticsShelfComparisonRow row;
        row.id = id;
        row.name = name;
        for (const StatisticsBookRecord& book : books) {
            if (ids.contains(book.id)) {
                ++row.book_count;
                row.total_characters += book.total_characters;
            }
        }
        std::vector<const StatisticsBookContribution*> shelf_contributions;
        for (const std::string& book_id : ids) {
            const auto position = contributions_by_book.find(book_id);
            if (position != contributions_by_book.end()) {
                shelf_contributions.insert(shelf_contributions.end(), position->second.begin(),
                                           position->second.end());
            }
        }
        for (const StatisticsBookContribution* contribution : shelf_contributions) {
            row.recorded_characters += contribution->characters;
            row.reading_time += contribution->reading_time;
        }
        row.average_speed_per_hour = contribution_speed(shelf_contributions);
        return row;
    };

    std::vector<StatisticsShelfComparisonRow> rows;
    std::set<std::string, std::less<>> shelved_ids;
    for (const niratan::books::BookShelf& shelf : shelves) {
        std::set<std::string, std::less<>> ids;
        for (const std::string& book_id : shelf.book_ids) {
            if (known_ids.contains(book_id)) {
                ids.insert(book_id);
            }
        }
        shelved_ids.insert(ids.begin(), ids.end());
        rows.push_back(build_row("shelf:" + shelf.name, shelf.name, ids));
    }

    std::set<std::string, std::less<>> unshelved_ids;
    for (const std::string& book_id : known_ids) {
        if (!shelved_ids.contains(book_id)) {
            unshelved_ids.insert(book_id);
        }
    }
    if (!unshelved_ids.empty()) {
        rows.push_back(build_row("unshelved", std::string(unshelved_name), unshelved_ids));
    }

    std::erase_if(rows,
                  [](const StatisticsShelfComparisonRow& row) { return row.book_count == 0; });
    std::ranges::sort(
        rows,
        [](const StatisticsShelfComparisonRow& left, const StatisticsShelfComparisonRow& right) {
            if (left.recorded_characters != right.recorded_characters) {
                return left.recorded_characters > right.recorded_characters;
            }
            if (left.name != right.name) {
                return left.name < right.name;
            }
            return left.id < right.id;
        });
    return rows;
}

int calendar_heat_max_characters(const std::vector<StatisticsDayAggregate>& days) {
    int maximum = 0;
    for (const StatisticsDayAggregate& day : days) {
        maximum = std::max(maximum, day.characters);
    }
    return std::max(maximum, 1);
}

double calendar_heat_factor(int characters, int max_characters) {
    if (characters <= 0 || max_characters <= 0) {
        return 0.0;
    }
    const double ratio = std::clamp(
        static_cast<double>(characters) / static_cast<double>(max_characters), 0.18, 1.0);
    return 0.18 + 0.72 * ratio;
}

}  // namespace niratan::statistics
