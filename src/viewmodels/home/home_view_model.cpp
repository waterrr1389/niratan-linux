// SPDX-License-Identifier: GPL-3.0-or-later

#include "viewmodels/home/home_view_model.h"

#include "models/books/library_model.h"
#include "services/books/book_storage.h"
#include "services/player/mining_history.h"
#include "services/player/mining_history_store.h"
#include "services/reader/book_session.h"
#include "services/settings/global_settings.h"
#include "services/storage/app_paths.h"
#include "viewmodels/library/library_book_entry.h"
#include "viewmodels/statistics/statistics_format.h"
#include "viewmodels/statistics/statistics_view_model.h"
#include "viewmodels/video/video_library_view_model.h"

#include <QDate>
#include <QDateTime>
#include <QHash>
#include <QLocale>
#include <QString>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace niratan::viewmodels {
namespace {

using books::BookStorage;
using books::LibraryBook;

constexpr int kRecentlyAddedLimit = 5;
constexpr int kContinueWatchingLimit = 3;
constexpr int kPastWeekDays = 7;
// Seconds between 1970-01-01 and the stored reference date, 2001-01-01.
constexpr double kReferenceOffset = 978307200.0;

const QString kDateKeyFormat = QStringLiteral("yyyy-MM-dd");

// The table of contents title of the bookmark's chapter; empty without one.
QString chapter_title(const BookStorage& storage, const LibraryBook& book) {
    if (!book.bookmark.has_value()) {
        return {};
    }
    const auto path = storage.epub_path(book.metadata);
    if (!path.has_value()) {
        return {};
    }
    const auto session = reader::BookSession::open(*path);
    if (!session.has_value()) {
        return {};
    }
    const int index = book.bookmark->chapter_index;
    if (index < 0 || index >= session->spine_count()) {
        return {};
    }
    const std::string title = session->chapter_title(index);
    if (title.empty() || title == session->spine_path(index)) {
        return {};
    }
    return QString::fromStdString(title);
}

QVariantMap most_recent_reading(const BookStorage& storage, const std::vector<LibraryBook>& books) {
    const LibraryBook* chosen = nullptr;
    double chosen_time = 0.0;
    for (const LibraryBook& book : books) {
        const double progress = books::book_progress(book);
        if (!(progress > 0.0 && progress < kLibraryBookFinished)) {
            continue;
        }
        const double time = book.bookmark.has_value() && book.bookmark->last_modified.has_value()
            ? *book.bookmark->last_modified
            : book.metadata.last_access;
        if (chosen == nullptr || time > chosen_time) {
            chosen = &book;
            chosen_time = time;
        }
    }
    if (chosen == nullptr) {
        return {};
    }
    QVariantMap entry = library_book_entry(storage, *chosen);
    entry.insert(QStringLiteral("chapterTitle"), chapter_title(storage, *chosen));
    entry.insert(QStringLiteral("lastReadText"),
                 player::mining_history_date_label(chosen_time, QDateTime::currentDateTime()));
    return entry;
}

QVariantList newest_books(const BookStorage& storage, const std::vector<LibraryBook>& books) {
    struct Added {
        const LibraryBook* book;
        std::optional<QDateTime> at;
        QString title;
    };
    std::vector<Added> added;
    added.reserve(books.size());
    for (const LibraryBook& book : books) {
        added.push_back({&book, storage.added_at(book.metadata),
                         QString::fromStdString(book.metadata.display_title())});
    }
    std::stable_sort(added.begin(), added.end(), [](const Added& left, const Added& right) {
        if (left.at.has_value() != right.at.has_value()) {
            return left.at.has_value();
        }
        if (left.at.has_value() && *left.at != *right.at) {
            return *left.at > *right.at;
        }
        if (left.at.has_value()) {
            return false;
        }
        const int title = QString::localeAwareCompare(left.title, right.title);
        if (title != 0) {
            return title < 0;
        }
        return left.book->metadata.folder < right.book->metadata.folder;
    });
    QVariantList result;
    for (const Added& entry : added) {
        if (result.size() == kRecentlyAddedLimit) {
            break;
        }
        QVariantMap row = library_book_entry(storage, *entry.book);
        row.insert(QStringLiteral("unread"),
                   row.value(QStringLiteral("progress")).toDouble() == 0.0);
        result.append(row);
    }
    return result;
}

// Seven days ending on the calendar's last day (the statistics day of today),
// or on today while the calendar is empty.
QVariantList week_ending_today(const QVariantList& calendar) {
    QHash<QString, int> characters;
    for (const QVariant& day : calendar) {
        const QVariantMap entry = day.toMap();
        characters.insert(entry.value(QStringLiteral("dateKey")).toString(),
                          entry.value(QStringLiteral("characters")).toInt());
    }
    QDate last = QDate::currentDate();
    if (!calendar.isEmpty()) {
        const QDate stored = QDate::fromString(
            calendar.last().toMap().value(QStringLiteral("dateKey")).toString(), kDateKeyFormat);
        if (stored.isValid()) {
            last = stored;
        }
    }
    QVariantList week;
    for (int offset = kPastWeekDays - 1; offset >= 0; --offset) {
        const QDate day = last.addDays(-offset);
        const QString key = day.toString(kDateKeyFormat);
        week.append(QVariantMap{
            {QStringLiteral("dateKey"), key},
            {QStringLiteral("characters"), characters.value(key, 0)},
            {QStringLiteral("isToday"), offset == 0},
            {QStringLiteral("weekday"), QLocale().dayName(day.dayOfWeek(), QLocale::NarrowFormat)},
        });
    }
    return week;
}

int mined_today() {
    const QDate today = QDate::currentDate();
    int count = 0;
    for (const player::MiningHistoryItem& item :
         player::MiningHistoryStore::at_data_root().load_snapshot().items) {
        const double unix_ms = std::floor((item.created_at + kReferenceOffset) * 1000.0);
        if (!std::isfinite(unix_ms)) {
            continue;
        }
        if (QDateTime::fromMSecsSinceEpoch(static_cast<qint64>(unix_ms)).date() == today) {
            ++count;
        }
    }
    return count;
}

}  // namespace

HomeViewModel::HomeViewModel(QObject* parent) : QObject(parent) {
    StatisticsViewModel* statistics = StatisticsViewModel::instance();
    connect(statistics, &StatisticsViewModel::dataChanged, this, &HomeViewModel::load_statistics);
    connect(statistics, &StatisticsViewModel::settingsChanged, this,
            &HomeViewModel::load_statistics);
    refresh();
}

HomeViewModel::~HomeViewModel() = default;

void HomeViewModel::setVideoLibrary(VideoLibraryViewModel* library) {
    if (video_library_ == library) {
        return;
    }
    if (video_library_ != nullptr) {
        disconnect(video_library_, nullptr, this, nullptr);
    }
    video_library_ = library;
    if (library != nullptr) {
        connect(library, &VideoLibraryViewModel::sectionsChanged, this,
                &HomeViewModel::load_watching);
        connect(library, &VideoLibraryViewModel::playbackHistoryRevisionChanged, this,
                &HomeViewModel::load_watching);
    }
    emit videoLibraryChanged();
    load_watching();
}

void HomeViewModel::refresh() {
    load_books();
    load_statistics();
    if (video_library_ != nullptr) {
        video_library_->refreshPlaybackHistory();
    }
    load_watching();
    StatisticsViewModel::instance()->refresh();
}

void HomeViewModel::load_books() {
    const BookStorage storage(storage::data_root());
    const std::vector<LibraryBook> books = storage.load_library_books();
    QVariantMap reading = most_recent_reading(storage, books);
    QVariantList added = newest_books(storage, books);
    if (reading == continue_reading_ && added == recently_added_) {
        return;
    }
    continue_reading_ = std::move(reading);
    recently_added_ = std::move(added);
    emit booksChanged();
}

void HomeViewModel::load_statistics() {
    const StatisticsViewModel* statistics = StatisticsViewModel::instance();
    const bool enabled =
        settings::GlobalSettings::at_data_root().statistics_preferences().preferences.enabled;
    QVariantMap today = statistics->today();
    today.insert(QStringLiteral("targetText"),
                 StatisticsFormat().dailyTarget(statistics->target_type(),
                                                statistics->duration_target_minutes(),
                                                statistics->character_target()));
    QVariantList week = week_ending_today(statistics->calendar_days());
    const int mined = mined_today();
    if (enabled == statistics_enabled_ && today == today_ && week == past_week_ &&
        mined == today_mined_cards_) {
        return;
    }
    statistics_enabled_ = enabled;
    today_ = std::move(today);
    past_week_ = std::move(week);
    today_mined_cards_ = mined;
    emit statisticsChanged();
}

void HomeViewModel::load_watching() {
    QVariantList rows = video_library_ != nullptr
        ? video_library_->continueWatchingRows(kContinueWatchingLimit)
        : QVariantList();
    if (rows == continue_watching_) {
        return;
    }
    continue_watching_ = std::move(rows);
    emit watchingChanged();
}

}  // namespace niratan::viewmodels
