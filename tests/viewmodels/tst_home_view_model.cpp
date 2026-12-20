// SPDX-License-Identifier: GPL-3.0-or-later
//
// Home dashboard ordering and counts. Continue reading is the most
// recently read book still in progress, recently added orders by the book
// folder's birth time, today's mined cards count the video mining history,
// and the past week ends today.
//
// The statistics view model is a process singleton that keeps the data root
// it was created with, so one temporary root serves the whole executable and
// cleanup() empties it between cases. The clock is the system clock: times
// are written relative to now, and statistics values are awaited because the
// snapshot loads on a worker thread.

#include "models/books/book.h"
#include "models/statistics/statistics.h"
#include "services/books/book_storage.h"
#include "services/player/mining_history_store.h"
#include "services/player/playback_history.h"
#include "services/statistics/statistics_storage.h"
#include "services/storage/app_paths.h"
#include "services/video/library_catalog.h"
#include "viewmodels/home/home_view_model.h"
#include "viewmodels/statistics/statistics_format.h"
#include "viewmodels/statistics/statistics_view_model.h"
#include "viewmodels/video/video_library_view_model.h"

#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QTime>
#include <QTimeZone>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QTest>

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "../support/statistics_settings.h"
#include "../support/zip_archive.h"
#include "data_root.h"

using niratan::books::Bookmark;
using niratan::books::BookMetadata;
using niratan::books::BookStorage;
using niratan::viewmodels::HomeViewModel;
using niratan::viewmodels::StatisticsFormat;
using niratan::viewmodels::StatisticsViewModel;
using niratan::viewmodels::VideoLibraryViewModel;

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

// Three chapters; the table of contents names the first two only.
bool write_contents_epub(const std::filesystem::path& path) {
    const std::pair<const char*, std::string_view> entries[]{
        {"mimetype", "application/epub+zip"},
        {"META-INF/container.xml",
         "<container xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\" "
         "version=\"1.0\"><rootfiles><rootfile full-path=\"book.opf\" "
         "media-type=\"application/oebps-package+xml\"/></rootfiles></container>"},
        {"book.opf",
         "<package xmlns=\"http://www.idpf.org/2007/opf\" version=\"3.0\">"
         "<metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\"><dc:title>Home</dc:title>"
         "</metadata><manifest>"
         "<item id=\"one\" href=\"one.xhtml\" media-type=\"application/xhtml+xml\"/>"
         "<item id=\"two\" href=\"two.xhtml\" media-type=\"application/xhtml+xml\"/>"
         "<item id=\"three\" href=\"three.xhtml\" media-type=\"application/xhtml+xml\"/>"
         "<item id=\"nav\" href=\"nav.xhtml\" media-type=\"application/xhtml+xml\" "
         "properties=\"nav\"/></manifest><spine><itemref idref=\"one\"/>"
         "<itemref idref=\"two\"/><itemref idref=\"three\"/></spine></package>"},
        {"nav.xhtml",
         "<html xmlns=\"http://www.w3.org/1999/xhtml\" "
         "xmlns:epub=\"http://www.idpf.org/2007/ops\"><body><nav epub:type=\"toc\"><ol>"
         "<li><a href=\"one.xhtml\">第一章</a></li><li><a href=\"two.xhtml\">第二章</a></li>"
         "</ol></nav></body></html>"},
        {"one.xhtml", "<html><body><p>あいうえお</p></body></html>"},
        {"two.xhtml", "<html><body><p>かきくけこ</p></body></html>"},
        {"three.xhtml", "<html><body><p>さしすせそ</p></body></html>"},
    };
    return niratan::test::write_zip(path, entries);
}

struct BookSpec {
    std::string folder;
    double progress = 0.0;
    // The bookmark's lastModified; none leaves it out.
    std::optional<double> last_modified;
    double last_access = 0.0;
    int chapter_index = 0;
    bool epub = false;
    bool cover = false;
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
    if (spec.epub) {
        book.epub = "book.epub";
    }
    if (spec.cover) {
        book.cover = "Books/" + spec.folder + "/cover.png";
    }
    QVERIFY(books.save_metadata(book));
    const auto directory = books.book_directory(spec.folder);
    QVERIFY(directory.has_value());
    if (spec.epub) {
        QVERIFY(write_contents_epub(*directory / "book.epub"));
    }
    if (spec.cover) {
        QFile cover(QString::fromStdString((*directory / "cover.png").string()));
        QVERIFY(cover.open(QIODevice::WriteOnly));
        cover.write("PNG");
    }
    if (spec.progress > 0.0) {
        Bookmark bookmark;
        bookmark.chapter_index = spec.chapter_index;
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

QString videos_directory() {
    return QDir::homePath() + QStringLiteral("/videos");
}

// Writes a one-byte stand-in for a video and returns its absolute path.
QString write_video(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write("1") != 1) {
        return {};
    }
    return QFileInfo(file).absoluteFilePath();
}

// Catalogs every file in the videos directory as one source.
void scan_videos() {
    niratan::video::LibraryStore store(niratan::storage::data_root() / "video_library.json");
    store.scan_source(store.add_source(std::filesystem::path(videos_directory().toStdString())).id);
}

// `count` scanned videos named Video 1..count, each resumable, the higher
// numbers played later; returns their paths in that order.
QStringList add_resumable_videos(int count) {
    QStringList paths;
    if (!QDir().mkpath(videos_directory())) {
        return paths;
    }
    for (int index = 1; index <= count; ++index) {
        paths.append(write_video(videos_directory() + QStringLiteral("/Video %1.mp4").arg(index)));
    }
    scan_videos();
    niratan::player::PlaybackHistory history(niratan::storage::data_root() /
                                             "video_playback_history.json");
    for (int index = 0; index < paths.size(); ++index) {
        history.save(paths[index], 20, 100,
                     QDateTime::fromSecsSinceEpoch(1000 + index * 100, QTimeZone::UTC));
    }
    return paths;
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
    void one_book_read_today_continues_reading();
    void the_newest_bookmark_in_progress_wins();
    void a_bookmark_without_a_time_uses_the_last_access();
    void chapter_title_needs_a_table_of_contents_entry();
    void statistics_follow_the_setting();
    void continue_watching_is_empty_without_resumable_videos();
    void continue_watching_lists_the_three_newest();
    void today_counts_the_mined_cards_of_today();
    void recently_added_lists_the_newest_books_first();
    void past_week_ends_today();
    void refresh_picks_up_changes_on_disk();

   private:
    niratan::test::TempDataRoot root_;
};

void HomeViewModelTest::initTestCase() {
    QVERIFY(root_.isValid());
}

void HomeViewModelTest::cleanup() {
    QVERIFY(
        QDir(QString::fromStdString(niratan::storage::data_root().string())).removeRecursively());
    QVERIFY(QDir(videos_directory()).removeRecursively());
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

void HomeViewModelTest::one_book_read_today_continues_reading() {
    QVERIFY(niratan::test::write_statistics_settings(true, QStringLiteral("Off")));
    BookSpec today = reading("今日の本", 0.42, minutes_ago(12));
    today.chapter_index = 1;
    today.epub = true;
    today.cover = true;
    add_book(today);
    add_daily_row("今日の本", QDate::currentDate(), 420, 900.0);

    HomeViewModel model;
    const QVariantMap book = model.continue_reading();
    QCOMPARE(book.value(QStringLiteral("folder")).toString(), QStringLiteral("今日の本"));
    QCOMPARE(book.value(QStringLiteral("title")).toString(), QStringLiteral("今日の本"));
    BookMetadata metadata;
    metadata.folder = "今日の本";
    metadata.cover = "Books/今日の本/cover.png";
    const auto cover = storage().cover_path(metadata);
    QVERIFY(cover.has_value());
    QCOMPARE(book.value(QStringLiteral("cover")).toString(),
             QUrl::fromLocalFile(QString::fromStdString(cover->string())).toString());
    QCOMPARE(book.value(QStringLiteral("chapterTitle")).toString(), QStringLiteral("第二章"));
    QCOMPARE(book.value(QStringLiteral("lastReadText")).toString(), QStringLiteral("12 min ago"));
    QCOMPARE(book.value(QStringLiteral("progress")).toDouble(), 0.42);
    QCOMPARE(book.value(QStringLiteral("percent")).toString(), QStringLiteral("42.0"));

    QVERIFY(model.statistics_enabled());
    QTRY_COMPARE(model.today().value(QStringLiteral("characters")).toInt(), 420);
    const QVariantMap statistics_today = StatisticsViewModel::instance()->today();
    for (auto entry = statistics_today.begin(); entry != statistics_today.end(); ++entry) {
        QCOMPARE(model.today().value(entry.key()), entry.value());
    }
    QCOMPARE(model.today().value(QStringLiteral("duration")).toDouble(), 900.0);
    const StatisticsViewModel* statistics = StatisticsViewModel::instance();
    QCOMPARE(model.today().value(QStringLiteral("targetText")).toString(),
             StatisticsFormat().dailyTarget(statistics->target_type(),
                                            statistics->duration_target_minutes(),
                                            statistics->character_target()));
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

// The spine path fallback of chapter_title is not shown.
void HomeViewModelTest::chapter_title_needs_a_table_of_contents_entry() {
    BookSpec untitled = reading("untitled", 0.9, minutes_ago(3));
    untitled.chapter_index = 2;
    untitled.epub = true;
    add_book(untitled);

    HomeViewModel model;
    QCOMPARE(model.continue_reading().value(QStringLiteral("folder")).toString(),
             QStringLiteral("untitled"));
    QCOMPARE(model.continue_reading().value(QStringLiteral("chapterTitle")).toString(), QString());
}

void HomeViewModelTest::statistics_follow_the_setting() {
    {
        HomeViewModel model;
        QVERIFY(!model.statistics_enabled());
    }
    QVERIFY(niratan::test::write_statistics_settings(false, QStringLiteral("Off")));
    {
        HomeViewModel model;
        QVERIFY(!model.statistics_enabled());
    }
    QVERIFY(niratan::test::write_statistics_settings(true, QStringLiteral("Off")));
    HomeViewModel model;
    QVERIFY(model.statistics_enabled());
}

void HomeViewModelTest::continue_watching_is_empty_without_resumable_videos() {
    QVERIFY(QDir().mkpath(videos_directory()));
    QVERIFY(!write_video(videos_directory() + QStringLiteral("/Unplayed.mp4")).isEmpty());
    scan_videos();

    HomeViewModel model;
    QVERIFY(model.continue_watching().isEmpty());
    VideoLibraryViewModel library;
    model.setVideoLibrary(&library);
    QCOMPARE(model.video_library(), &library);
    QVERIFY(model.continue_watching().isEmpty());
}

// The library page's own mode, search and filter neither change nor limit it.
void HomeViewModelTest::continue_watching_lists_the_three_newest() {
    add_resumable_videos(5);
    VideoLibraryViewModel library;
    library.setDisplayMode(QStringLiteral("all"));
    library.setSearchText(QStringLiteral("Video 1"));

    HomeViewModel model;
    model.setVideoLibrary(&library);
    QCOMPARE(values(model.continue_watching(), QStringLiteral("displayTitle")),
             QStringList({QStringLiteral("Video 5"), QStringLiteral("Video 4"),
                          QStringLiteral("Video 3")}));
    QCOMPARE(model.continue_watching(), library.continueWatchingRows(3));
    QCOMPARE(library.displayMode(), QStringLiteral("all"));
    QCOMPARE(library.searchText(), QStringLiteral("Video 1"));
    QVERIFY(!library.showUnfinishedOnly());

    model.setVideoLibrary(nullptr);
    QVERIFY(model.continue_watching().isEmpty());
}

// Local midnight bounds the day.
void HomeViewModelTest::today_counts_the_mined_cards_of_today() {
    const QDateTime midnight(QDate::currentDate(), QTime(0, 0));
    add_mining_record("A", midnight.addSecs(1));
    add_mining_record("B", midnight.addSecs(2));
    add_mining_record("C", midnight.addSecs(-3600));

    HomeViewModel model;
    QCOMPARE(model.today_mined_cards(), 2);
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

void HomeViewModelTest::refresh_picks_up_changes_on_disk() {
    add_book(reading("before", 0.5, minutes_ago(60)));
    add_book(reading("after", 0.5, minutes_ago(120)));
    const QStringList videos = add_resumable_videos(2);
    VideoLibraryViewModel library;
    HomeViewModel model;
    model.setVideoLibrary(&library);
    QCOMPARE(model.continue_reading().value(QStringLiteral("folder")).toString(),
             QStringLiteral("before"));
    QCOMPARE(values(model.continue_watching(), QStringLiteral("displayTitle")),
             QStringList({QStringLiteral("Video 2"), QStringLiteral("Video 1")}));
    QVERIFY(!model.statistics_enabled());
    QCOMPARE(model.today_mined_cards(), 0);

    add_book(reading("after", 0.6, minutes_ago(1)));
    niratan::player::PlaybackHistory history(niratan::storage::data_root() /
                                             "video_playback_history.json");
    history.save(videos[0], 30, 100);
    add_mining_record("new", QDateTime::currentDateTime());
    QVERIFY(niratan::test::write_statistics_settings(true, QStringLiteral("Off")));

    model.refresh();
    QCOMPARE(model.continue_reading().value(QStringLiteral("folder")).toString(),
             QStringLiteral("after"));
    QCOMPARE(values(model.continue_watching(), QStringLiteral("displayTitle")),
             QStringList({QStringLiteral("Video 1"), QStringLiteral("Video 2")}));
    QVERIFY(model.statistics_enabled());
    QCOMPARE(model.today_mined_cards(), 1);
}

QTEST_GUILESS_MAIN(HomeViewModelTest)
#include "tst_home_view_model.moc"
