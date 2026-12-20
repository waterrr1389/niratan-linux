// SPDX-License-Identifier: GPL-3.0-or-later
//
// Helpers shared by the two halves of models/statistics/dashboard_models
// (dashboard_models.cpp and dashboard_charts.cpp). Module-private: nothing
// outside src/models/statistics includes it.

#pragma once

#include <QDate>

#include <map>
#include <optional>
#include <vector>

#include "models/statistics/dashboard_models.h"

namespace niratan::statistics::detail {

bool is_speed_sample(int characters, double reading_time);

struct SpeedSample {
    double characters;
    double time;
};

std::optional<int> speed_of_samples(const std::vector<SpeedSample>& samples);

std::optional<int> weighted_speed(const std::vector<const StatisticsDayAggregate*>& days);

std::map<QDate, const StatisticsDayAggregate*>
index_days(const std::vector<StatisticsDayAggregate>& days);

QDate month_start(QDate day);

}  // namespace niratan::statistics::detail
