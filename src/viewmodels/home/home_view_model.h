// SPDX-License-Identifier: GPL-3.0-or-later
//
// State behind the Home dashboard. It gathers what the user is in the middle
// of from the services and view models that already own it. Nothing is stored
// and no setting is added.
//
// Properties and the signal each notifies through:
//
//   booksChanged
//     continueReading  {folder, title, cover, chapterTitle, lastReadText,
//                       progress, percent}; empty when no book is in progress.
//     recentlyAdded    at most five {folder, title, cover, progress, percent,
//                       finished, unread}.
//   statisticsChanged
//     statisticsEnabled  the global enableStatistics setting (default false).
//     today              StatisticsViewModel::today() unchanged plus
//                        targetText, StatisticsFormat::dailyTarget of the
//                        statistics view model's target settings.
//     pastWeek           seven {dateKey, characters, isToday, weekday},
//                        oldest first, ending today.
//     todayMinedCards    video mining history records created today.
//   watchingChanged
//     continueWatching   at most three rows of the video library's Continue
//                        Watching, the library's own row maps.
//   videoLibraryChanged
//     videoLibrary       the page's video library model (not owned; may be
//                        null).
//
// Rules a caller relies on:
// - Continue reading is the book with 0 < book_progress < 0.999 (the
//   Bookshelf's Currently Reading rule) whose bookmark lastModified is newest;
//   a bookmark without lastModified counts at the book's lastAccess. Equal
//   times keep the earlier book in BookStorage::load_library_books order.
//   A finished book is never offered.
// - title, cover, progress and percent are what the Bookshelf shows for the
//   book: the display title, the cover as a file URL string (empty without
//   one), book_progress and QString::number(progress * 100, 'f', 1).
// - chapterTitle is BookSession::chapter_title of the bookmark's chapter in
//   the book's EPUB. It is empty when the book has no EPUB, the EPUB does not
//   open, the chapter is out of range or has no table of contents title (the
//   spine path fallback is not shown). Only that one EPUB is opened.
// - lastReadText is player::mining_history_date_label of the time continue
//   reading used, both stored in seconds since 2001-01-01.
// - Recently added orders by BookStorage::added_at, newest first; books
//   without one follow, by display title (QString::localeAwareCompare), then
//   folder. finished is progress >= 0.999, unread is progress == 0.
// - pastWeek is the last seven entries of StatisticsViewModel::calendarDays(),
//   whose window ends on the statistics day of today; isToday is true only on
//   the last. weekday is QLocale().dayName(day, QLocale::NarrowFormat).
// - todayMinedCards counts records whose createdAt falls on today's local
//   calendar date (local midnight boundary). The history keeps only its
//   configured number of newest records, so the count is bounded by it.
// - continueWatching is videoLibrary->continueWatchingRows(3); it leaves the
//   library's display mode, search text and unfinished filter alone and does
//   not depend on them.
//
// Loading: construction loads every property once and starts a statistics
// refresh, so a page shows data on its first frame. refresh() reloads every
// property and calls StatisticsViewModel::instance()->refresh(). today and
// pastWeek also reload when the statistics view model emits dataChanged or
// settingsChanged; continueWatching reloads when the video library emits
// sectionsChanged or playbackHistoryRevisionChanged, and when videoLibrary is
// replaced. Opening a book, a video or Statistics is not a command here: the
// page uses the commands the Bookshelf, the video library and the window
// already use.

#pragma once

#include <QObject>
#include <QPointer>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

// moc needs the complete type for the videoLibrary property.
Q_MOC_INCLUDE("viewmodels/video/video_library_view_model.h")

namespace niratan::viewmodels {

class VideoLibraryViewModel;

class HomeViewModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantMap continueReading READ continue_reading NOTIFY booksChanged)
    Q_PROPERTY(QVariantList recentlyAdded READ recently_added NOTIFY booksChanged)
    Q_PROPERTY(bool statisticsEnabled READ statistics_enabled NOTIFY statisticsChanged)
    Q_PROPERTY(QVariantMap today READ today NOTIFY statisticsChanged)
    Q_PROPERTY(QVariantList pastWeek READ past_week NOTIFY statisticsChanged)
    Q_PROPERTY(int todayMinedCards READ today_mined_cards NOTIFY statisticsChanged)
    Q_PROPERTY(niratan::viewmodels::VideoLibraryViewModel* videoLibrary READ video_library WRITE
                   setVideoLibrary NOTIFY videoLibraryChanged)
    Q_PROPERTY(QVariantList continueWatching READ continue_watching NOTIFY watchingChanged)

   public:
    explicit HomeViewModel(QObject* parent = nullptr);
    ~HomeViewModel() override;

    QVariantMap continue_reading() const { return continue_reading_; }
    QVariantList recently_added() const { return recently_added_; }
    bool statistics_enabled() const { return statistics_enabled_; }
    QVariantMap today() const { return today_; }
    QVariantList past_week() const { return past_week_; }
    int today_mined_cards() const { return today_mined_cards_; }
    VideoLibraryViewModel* video_library() const { return video_library_; }
    void setVideoLibrary(VideoLibraryViewModel* library);
    QVariantList continue_watching() const { return continue_watching_; }

    Q_INVOKABLE void refresh();

   signals:
    void booksChanged();
    void statisticsChanged();
    void watchingChanged();
    void videoLibraryChanged();

   private:
    void load_books();
    void load_statistics();
    void load_watching();

    QVariantMap continue_reading_;
    QVariantList recently_added_;
    bool statistics_enabled_ = false;
    QVariantMap today_;
    QVariantList past_week_;
    int today_mined_cards_ = 0;
    QPointer<VideoLibraryViewModel> video_library_;
    QVariantList continue_watching_;
};

}  // namespace niratan::viewmodels
