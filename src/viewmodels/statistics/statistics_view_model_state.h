// SPDX-License-Identifier: GPL-3.0-or-later
//
// The state StatisticsViewModel's two source files share, with the type names
// and the ranking page size they use. Module-private: nothing outside
// src/viewmodels/statistics includes it.

#pragma once

#include "statistics_view_model.h"

#include <QDate>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <cstdint>
#include <optional>
#include <vector>

#include "models/statistics/dashboard_models.h"
#include "models/statistics/statistics.h"
#include "services/books/book_storage.h"
#include "services/books/library_watch.h"
#include "services/settings/global_settings.h"
#include "services/storage/app_roots.h"

namespace niratan::viewmodels {
namespace {

using niratan::books::BookInfo;
using niratan::books::BookMetadata;
using niratan::books::BookShelf;
using niratan::books::BookStorage;
using niratan::books::LibraryWatch;
using niratan::statistics::DailyTargetType;
using niratan::statistics::Statistics;
using niratan::statistics::StatisticsBookRankingMetric;
using niratan::statistics::StatisticsBookRankingRow;
using niratan::statistics::StatisticsBookSnapshotInput;
using niratan::statistics::StatisticsDashboardSnapshot;
using niratan::statistics::StatisticsDateRange;
using niratan::statistics::StatisticsDayAggregate;
using niratan::statistics::StatisticsRangeMode;
using niratan::statistics::StatisticsRangeSummary;
using niratan::statistics::StatisticsShelfComparisonRow;
using niratan::statistics::StatisticsSpeedSummary;
using niratan::statistics::StatisticsTargetSettings;
using niratan::statistics::StatisticsTodaySummary;
using niratan::statistics::StatisticsTrendGrain;
using niratan::statistics::StatisticsTrendMetric;
using niratan::statistics::StatisticsTrendPoint;
using niratan::statistics::StatisticsWeekSummary;

// statisticsBookRankingLimit in StatisticsDashboardView.swift.
constexpr int kRankingPageSize = 12;

}  // namespace

struct StatisticsViewModel::State {
    State()
        : storage(storage::data_root()), global(settings::GlobalSettings::at_data_root()),
          library_watch(LibraryWatch::at_data_root()) {}

    BookStorage storage;
    settings::GlobalSettings global;
    StatisticsTargetSettings settings;
    StatisticsDashboardSnapshot snapshot;
    std::vector<BookShelf> shelves;
    LibraryWatch library_watch;
    std::uint64_t load_generation = 0;
    bool loading = false;
    bool has_loaded = false;
    bool has_corrupt_statistics = false;

    QDate today;
    QDate anchor;
    QDate selected;
    bool anchor_explicit = false;
    bool selected_explicit = false;

    int range_mode = 0;
    int grain = 0;
    int metric = 0;
    int ranking_metric = 0;
    int ranking_limit = kRankingPageSize;

    QDate range_start;
    QDate range_end;
    QVariantMap today_view;
    QVariantMap week_view;
    QVariantMap range_view;
    QVariantMap speed_view;
    QVariantList calendar_view;
    QVariantList trend_view;
    QVariantList ranking_view;
    QVariantList shelf_view;
    std::optional<books::BookMetadata> detail_book;
    QVariantList detail_days;
    QString detail_error;
    bool ranking_has_more = false;
};

}  // namespace niratan::viewmodels
