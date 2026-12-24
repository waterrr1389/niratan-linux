// SPDX-License-Identifier: GPL-3.0-or-later
//
// Home dashboard ordering and counts. Continue reading is the most
// recently read book still in progress, recently added orders by the book
// folder's birth time, today's mined cards count the Anki cards made today,
// and the past week ends today.
//
// The statistics view model is a process singleton that keeps the data root
// it was created with, so one temporary root serves the whole executable and
// cleanup() empties it between cases. The clock is the system clock: times
// are written relative to now, and statistics values are awaited because the
// snapshot loads on a worker thread.

#include "models/books/book.h"
#include "models/statistics/statistics.h"
#include "services/anki/card_count.h"
#include "services/books/book_storage.h"
#include "services/player/mining_history_store.h"
#include "services/statistics/statistics_storage.h"
#include "services/storage/app_paths.h"
#include "viewmodels/home/home_view_model.h"
#include "viewmodels/video/video_library_view_model.h"

#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QTime>
#include <QVariantList>
#include <QVariantMap>
#include <QTest>

#include <optional>
#include <string>
#include <utility>

#include "data_root.h"

using niratan::books::Bookmark;
using niratan::books::BookMetadata;
using niratan::books::BookStorage;
using niratan::viewmodels::HomeViewModel;

namespace {

constexpr double kReferenceOffset = 978307200.0;

BookStorage storage() {
    return BookStorage(niratan::storage::data_root());
}

// Seconds since 2001-01-01, the clock bookmarks and mining records use.
double reference_seconds(const QDateTime& time) {
    return static_cast<double>(time.toMSecsSinceEpoch()) / 1000.0 - kReferenceOffset;
}

double minutes_ago(int minutes) {
    return reference_seconds(QDateTime::currentDateTime()) - minutes * 60.0 - 10.0;
}

struct BookSpec {
    std::string folder;
    double progress = 0.0;
    // The bookmark's lastModified; none leaves it out.
    std::optional<double> last_modified;
    double last_access = 0.0;
};

BookSpec reading(std::string folder, double progress, std::optional<double> last_modified) {
    BookSpec spec;
    spec.folder = std::move(folder);
    spec.progress = progress;
    spec.last_modified = last_modified;
    return spec;
}

// A book of 1000 characters with a bookmark at `progress`; progress 0 writes
// no bookmark.
void add_book(const BookSpec& spec) {
    const BookStorage books = storage();
    BookMetadata book;
    book.id = "ID-" + spec.folder;
    book.title = spec.folder;
    book.folder = spec.folder;
    book.character_count = 1000;
    book.last_access = spec.last_access;
    QVERIFY(books.save_metadata(book));
    if (spec.progress > 0.0) {
        Bookmark bookmark;
        bookmark.progress = spec.progress;
        bookmark.character_count = static_cast<int>(spec.progress * 1000);
        bookmark.last_modified = spec.last_modified;
        QVERIFY(books.save_bookmark(spec.folder, bookmark));
    }
}

void add_daily_row(const std::string& folder, const QDate& day, int characters, double seconds) {
    const auto directory = storage().book_directory(folder);
    QVERIFY(directory.has_value());
    niratan::statistics::Statistics row;
    row.title = folder;
    row.date_key = day.toString(QStringLiteral("yyyy-MM-dd")).toStdString();
    row.characters_read = characters;
    row.reading_time = seconds;
    QVERIFY(niratan::statistics::import_daily_statistics(
        *directory, {row}, niratan::statistics::StatisticsSyncMode::replace, 0));
}

void add_mining_record(const std::string& id, const QDateTime& created) {
    niratan::player::MiningHistoryItem item;
    item.id = id;
    item.created_at = reference_seconds(created);
    item.subtitle_text = "字幕";
    item.video_file_name = "video.mp4";
    item.video_title = "video";
    item.subtitle_source_name = "video.mp4";
    QVERIFY(niratan::player::MiningHistoryStore::at_data_root().add(item, 25));
}

QStringList values(const QVariantList& rows, const QString& key) {
    QStringList result;
    for (const QVariant& row : rows) {
        result.append(row.toMap().value(key).toString());
    }
    return result;
}

QString today_key() {
    return QDate::currentDate().toString(QStringLiteral("yyyy-MM-dd"));
}

int past_week_characters(const HomeViewModel& model, int index) {
    return model.past_week().value(index).toMap().value(QStringLiteral("characters")).toInt();
}

}  // namespace

class HomeViewModelTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void cleanup();
    void no_book_leaves_the_cards_empty();
    void the_newest_bookmark_in_progress_wins();
    void a_bookmark_without_a_time_uses_the_last_access();
    void today_counts_the_mined_cards_of_today();
    void recently_added_lists_the_newest_books_first();
    void past_week_ends_today();

   private:
    niratan::test::TempDataRoot root_;
};

void HomeViewModelTest::initTestCase() {
    QVERIFY(root_.isValid());
}

void HomeViewModelTest::cleanup() {
    QVERIFY(
        QDir(QString::fromStdString(niratan::storage::data_root().string())).removeRecursively());
}

// Runs first, so the statistics singleton has not loaded yet: the past week
// already holds seven empty days ending today.
void HomeViewModelTest::no_book_leaves_the_cards_empty() {
    HomeViewModel model;

    QVERIFY(model.continue_reading().isEmpty());
    QVERIFY(model.recently_added().isEmpty());
    QVERIFY(!model.statistics_enabled());
    QCOMPARE(model.today_mined_cards(), 0);
    QVERIFY(model.video_library() == nullptr);
    QVERIFY(model.continue_watching().isEmpty());

    const QVariantList week = model.past_week();
    QCOMPARE(week.size(), 7);
    QCOMPARE(week.last().toMap().value(QStringLiteral("dateKey")).toString(), today_key());
    for (int index = 0; index < week.size(); ++index) {
        QCOMPARE(past_week_characters(model, index), 0);
    }
}

// A finished book read later is never offered.
void HomeViewModelTest::the_newest_bookmark_in_progress_wins() {
    add_book(reading("older", 0.3, minutes_ago(90)));
    add_book(reading("newer", 0.6, minutes_ago(30)));
    add_book(reading("finished", 1.0, minutes_ago(5)));
    BookSpec unread = reading("unread", 0.0, std::nullopt);
    unread.last_access = minutes_ago(1);
    add_book(unread);

    HomeViewModel model;
    const QVariantMap book = model.continue_reading();
    QCOMPARE(book.value(QStringLiteral("folder")).toString(), QStringLiteral("newer"));
    QCOMPARE(book.value(QStringLiteral("lastReadText")).toString(), QStringLiteral("30 min ago"));
    QCOMPARE(book.value(QStringLiteral("cover")).toString(), QString());
    QCOMPARE(book.value(QStringLiteral("chapterTitle")).toString(), QString());
    QCOMPARE(book.value(QStringLiteral("percent")).toString(), QStringLiteral("60.0"));
}

void HomeViewModelTest::a_bookmark_without_a_time_uses_the_last_access() {
    add_book(reading("stamped", 0.5, minutes_ago(10)));
    BookSpec accessed = reading("accessed", 0.2, std::nullopt);
    accessed.last_access = minutes_ago(2);
    add_book(accessed);

    HomeViewModel model;
    const QVariantMap book = model.continue_reading();
    QCOMPARE(book.value(QStringLiteral("folder")).toString(), QStringLiteral("accessed"));
    QCOMPARE(book.value(QStringLiteral("lastReadText")).toString(), QStringLiteral("2 min ago"));
}

// Anki cards count, on the day they were made; a saved subtitle line is none.
void HomeViewModelTest::today_counts_the_mined_cards_of_today() {
    add_mining_record("A", QDateTime::currentDateTime());
    const QDate today = QDate::currentDate();
    const auto root = niratan::storage::data_root();
    HomeViewModel model;
    QCOMPARE(model.today_mined_cards(), 0);

    QVERIFY(niratan::anki::count_card_made(root, today.addDays(-1)));
    QVERIFY(niratan::anki::count_card_made(root, today));
    QVERIFY(niratan::anki::count_card_made(root, today));
    model.refresh();
    QCOMPARE(model.today_mined_cards(), 2);
    QCOMPARE(niratan::anki::cards_made(root, today.addDays(-1)), 1);
}

// Only the five newest; each shows Finished, Unread or its percentage.
void HomeViewModelTest::recently_added_lists_the_newest_books_first() {
    const QStringList folders{QStringLiteral("first"), QStringLiteral("second"),
                              QStringLiteral("third"), QStringLiteral("fourth"),
                              QStringLiteral("fifth"), QStringLiteral("sixth")};
    const double progress[]{0.5, 0.5, 0.25, 0.0, 1.0, 0.5};
    for (int index = 0; index < folders.size(); ++index) {
        add_book(reading(folders[index].toStdString(), progress[index], std::nullopt));
        // Birth times are read in milliseconds.
        QTest::qSleep(20);
    }
    const QString books = QString::fromStdString(storage().books_directory().string());
    if (!QFileInfo(books).birthTime().isValid()) {
        QSKIP("The data root's filesystem records no birth time.");
    }

    HomeViewModel model;
    const QVariantList added = model.recently_added();
    QCOMPARE(
        values(added, QStringLiteral("folder")),
        QStringList({QStringLiteral("sixth"), QStringLiteral("fifth"), QStringLiteral("fourth"),
                     QStringLiteral("third"), QStringLiteral("second")}));
    const QVariantMap finished = added.value(1).toMap();
    QVERIFY(finished.value(QStringLiteral("finished")).toBool());
    QVERIFY(!finished.value(QStringLiteral("unread")).toBool());
    QCOMPARE(finished.value(QStringLiteral("progress")).toDouble(), 1.0);
    const QVariantMap unread = added.value(2).toMap();
    QVERIFY(unread.value(QStringLiteral("unread")).toBool());
    QVERIFY(!unread.value(QStringLiteral("finished")).toBool());
    QCOMPARE(unread.value(QStringLiteral("percent")).toString(), QStringLiteral("0.0"));
    const QVariantMap reading = added.value(3).toMap();
    QVERIFY(!reading.value(QStringLiteral("unread")).toBool());
    QVERIFY(!reading.value(QStringLiteral("finished")).toBool());
    QCOMPARE(reading.value(QStringLiteral("percent")).toString(), QStringLiteral("25.0"));
    QCOMPARE(reading.value(QStringLiteral("title")).toString(), QStringLiteral("third"));
    QCOMPARE(reading.value(QStringLiteral("cover")).toString(), QString());
}

void HomeViewModelTest::past_week_ends_today() {
    add_book(reading("week", 0.5, minutes_ago(1)));
    add_daily_row("week", QDate::currentDate().addDays(-3), 700, 600.0);

    HomeViewModel model;
    QTRY_COMPARE(past_week_characters(model, 3), 700);
    const QVariantList week = model.past_week();
    QCOMPARE(week.size(), 7);
    for (int index = 0; index < week.size(); ++index) {
        const QDate day = QDate::currentDate().addDays(index - 6);
        const QVariantMap entry = week[index].toMap();
        QCOMPARE(entry.value(QStringLiteral("dateKey")).toString(),
                 day.toString(QStringLiteral("yyyy-MM-dd")));
        QCOMPARE(entry.value(QStringLiteral("isToday")).toBool(), index == 6);
        QCOMPARE(entry.value(QStringLiteral("weekday")).toString(),
                 QLocale().dayName(day.dayOfWeek(), QLocale::NarrowFormat));
        if (index != 3) {
            QCOMPARE(entry.value(QStringLiteral("characters")).toInt(), 0);
        }
    }
}

QTEST_GUILESS_MAIN(HomeViewModelTest)
#include "tst_home_view_model.moc"
