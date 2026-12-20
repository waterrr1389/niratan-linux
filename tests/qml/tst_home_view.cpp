// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Home page loads without a QML
// warning and fits the default window's detail (960x640 less the 240-wide
// sidebar), the cards' visibility follows HomeViewModel (Continue watching
// and Recently added hidden while empty, Today's off state while statistics
// are off), and a real click on a card or an entry reaches the command the
// Bookshelf, the video library or the window uses: bookOpened from
// LibraryViewModel.openBook, videoOpened with the URL
// VideoLibraryViewModel.openUrl gives, statisticsRequested and
// settingsRequested. No size, spacing or colour is asserted.
//
// The statistics view model is a process singleton that keeps the data root
// it was created with, so one temporary root serves the whole executable and
// cleanup() empties it between cases.

#include "../viewmodels/data_root.h"
#include "../viewmodels/setup_step.h"

#include "models/books/book.h"
#include "services/books/book_storage.h"
#include "services/player/playback_history.h"
#include "services/storage/app_paths.h"
#include "services/video/library_catalog.h"
#include "../support/qml_messages.h"
#include "../support/qml_test_app.h"
#include "../support/quick_items.h"
#include "../support/statistics_settings.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QMetaObject>
#include <QObject>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTimeZone>
#include <QUrl>
#include <QVariantMap>
#include <QTest>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <filesystem>
#include <memory>
#include <string>

namespace {

using niratan::test::collect_qml_messages;
using niratan::test::error_text;
using niratan::test::g_previous_handler;
using niratan::test::item_named;
using niratan::test::items_named;
using niratan::test::shown;
using niratan::test::visual_texts;
using niratan::test::warnings_after;

// The default window's detail beside the 240-wide sidebar.
const QSize kDetailSize(720, 640);

QString videos_directory() {
    return QDir::homePath() + QStringLiteral("/videos");
}

// A book of 1000 characters with a bookmark at `progress` written `minutes`
// ago.
void add_book(const std::string& folder, double progress, int minutes) {
    const niratan::books::BookStorage storage(niratan::storage::data_root());
    niratan::books::BookMetadata book;
    book.id = "ID-" + folder;
    book.title = folder;
    book.folder = folder;
    book.character_count = 1000;
    QVERIFY(storage.save_metadata(book));
    niratan::books::Bookmark bookmark;
    bookmark.progress = progress;
    bookmark.character_count = static_cast<int>(progress * 1000);
    bookmark.last_modified = niratan::books::reference_now() - 60.0 * minutes;
    QVERIFY(storage.save_bookmark(folder, bookmark));
}

// One scanned video, resumable at a fifth of its length.
QString add_resumable_video() {
    if (!QDir().mkpath(videos_directory())) {
        return {};
    }
    QFile file(videos_directory() + QStringLiteral("/Episode.mp4"));
    if (!file.open(QIODevice::WriteOnly) || file.write("1") != 1) {
        return {};
    }
    file.close();
    const auto root = niratan::storage::data_root();
    niratan::video::LibraryStore store(root / "video_library.json");
    store.scan_source(store.add_source(std::filesystem::path(videos_directory().toStdString())).id);
    niratan::player::PlaybackHistory history(root / "video_playback_history.json");
    const QString path = QFileInfo(file).absoluteFilePath();
    history.save(path, 20, 100);
    return path;
}

QPoint centre_of(QQuickItem* item) {
    return item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint();
}

}  // namespace

class HomeViewTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void cleanup();
    void an_empty_library_loads_with_the_empty_states();
    void cards_follow_the_model();
    void a_click_on_continue_reading_opens_the_book();
    void a_click_on_today_asks_for_statistics();
    void a_click_on_past_week_asks_for_statistics();
    void a_click_on_a_recent_entry_opens_the_book();
    void a_click_on_a_watching_entry_opens_the_video();
    void the_off_state_link_asks_for_settings();

   private:
    // Creates the page in `window_` at the detail size and shows it; the
    // cards have finished their entrance when it returns.
    void create_page();
    QQuickItem* card(const QString& name) const;

    niratan::test::TempDataRoot root_;
    std::unique_ptr<QQmlEngine> engine_;
    std::unique_ptr<QQuickWindow> window_;
    std::unique_ptr<QObject> page_;
};

void HomeViewTest::initTestCase() {
    QVERIFY(root_.isValid());
    g_previous_handler = qInstallMessageHandler(collect_qml_messages);
}

void HomeViewTest::cleanup() {
    page_.reset();
    window_.reset();
    engine_.reset();
    QVERIFY(
        QDir(QString::fromStdString(niratan::storage::data_root().string())).removeRecursively());
    QVERIFY(QDir(videos_directory()).removeRecursively());
}

void HomeViewTest::create_page() {
    engine_ = std::make_unique<QQmlEngine>();
    window_ = std::make_unique<QQuickWindow>();
    window_->resize(kDetailSize);
    QQmlComponent component(
        engine_.get(), QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/pages/HomePage.qml")));
    QVERIFY2(!component.isError(), qPrintable(error_text(component)));
    page_.reset(component.beginCreate(engine_->rootContext()));
    QVERIFY2(page_, qPrintable(error_text(component)));
    auto* item = qobject_cast<QQuickItem*>(page_.get());
    QVERIFY(item);
    item->setParentItem(window_->contentItem());
    item->setSize(kDetailSize);
    component.completeCreate();
    window_->show();
    QVERIFY(QTest::qWaitForWindowExposed(window_.get()));
    for (QQuickItem* shown_card :
         {card(QStringLiteral("homeContinueReadingCard")), card(QStringLiteral("homeTodayCard")),
          card(QStringLiteral("homeWeekCard"))}) {
        QVERIFY(shown_card);
        QTRY_COMPARE(shown_card->property("entranceOpacity").toReal(), 1.0);
    }
    const QString warnings = warnings_after(QStringLiteral("HomePage"));
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings));
}

QQuickItem* HomeViewTest::card(const QString& name) const {
    return item_named(qobject_cast<QQuickItem*>(page_.get()), name);
}

void HomeViewTest::an_empty_library_loads_with_the_empty_states() {
    NIRATAN_SETUP(create_page());

    QVERIFY(shown(card(QStringLiteral("homeContinueReadingCard"))));
    QVERIFY(!shown(card(QStringLiteral("homeContinueWatchingCard"))));
    QVERIFY(!shown(card(QStringLiteral("homeRecentlyAddedCard"))));
    QVERIFY(shown(card(QStringLiteral("homeWeekCard"))));
    const QStringList texts = visual_texts(card(QStringLiteral("homeContinueReadingCard")));
    QVERIFY2(texts.contains(QStringLiteral("No book in progress")), qPrintable(texts.join('|')));
    QVERIFY2(texts.contains(QStringLiteral("Import EPUB")), qPrintable(texts.join('|')));
    QVERIFY(shown(item_named(card(QStringLiteral("homeTodayCard")),
                             QStringLiteral("homeStatisticsSettingsLink"))));
}

void HomeViewTest::cards_follow_the_model() {
    QVERIFY(niratan::test::write_statistics_settings(true, QStringLiteral("Off")));
    add_book("reading", 0.5, 12);
    QVERIFY(!add_resumable_video().isEmpty());
    NIRATAN_SETUP(create_page());

    QVERIFY(shown(card(QStringLiteral("homeContinueWatchingCard"))));
    QVERIFY(shown(card(QStringLiteral("homeRecentlyAddedCard"))));
    QCOMPARE(items_named(card(QStringLiteral("homeRecentlyAddedCard")),
                         QStringLiteral("homeRecentEntry"))
                 .size(),
             1);
    QCOMPARE(items_named(card(QStringLiteral("homeContinueWatchingCard")),
                         QStringLiteral("homeWatchingEntry"))
                 .size(),
             1);
    QVERIFY(!shown(item_named(card(QStringLiteral("homeTodayCard")),
                              QStringLiteral("homeStatisticsSettingsLink"))));
    // Every card fits the detail's width; the page may scroll vertically.
    for (const QString& name :
         {QStringLiteral("homeContinueReadingCard"), QStringLiteral("homeContinueWatchingCard"),
          QStringLiteral("homeTodayCard"), QStringLiteral("homeWeekCard"),
          QStringLiteral("homeRecentlyAddedCard")}) {
        const QRectF bounds = card(name)->mapRectToScene(card(name)->boundingRect());
        QVERIFY2(bounds.left() >= 0 && bounds.right() <= kDetailSize.width(), qPrintable(name));
    }
    const QStringList texts = visual_texts(card(QStringLiteral("homeContinueReadingCard")));
    QVERIFY2(texts.contains(QStringLiteral("reading")), qPrintable(texts.join('|')));
    QVERIFY2(texts.contains(QStringLiteral("12 min ago")), qPrintable(texts.join('|')));
}

void HomeViewTest::a_click_on_continue_reading_opens_the_book() {
    add_book("reading", 0.5, 12);
    NIRATAN_SETUP(create_page());

    QSignalSpy opened(page_.get(), SIGNAL(bookOpened(QString)));
    QTest::mouseClick(window_.get(), Qt::LeftButton, Qt::NoModifier,
                      centre_of(card(QStringLiteral("homeContinueReadingCard"))));
    QCOMPARE(opened.size(), 1);
    QCOMPARE(opened.first().first().toString(), QStringLiteral("reading"));
}

void HomeViewTest::a_click_on_today_asks_for_statistics() {
    QVERIFY(niratan::test::write_statistics_settings(true, QStringLiteral("Off")));
    NIRATAN_SETUP(create_page());

    QSignalSpy requested(page_.get(), SIGNAL(statisticsRequested()));
    QTest::mouseClick(window_.get(), Qt::LeftButton, Qt::NoModifier,
                      centre_of(card(QStringLiteral("homeTodayCard"))));
    QCOMPARE(requested.size(), 1);
}

void HomeViewTest::a_click_on_past_week_asks_for_statistics() {
    NIRATAN_SETUP(create_page());

    QSignalSpy requested(page_.get(), SIGNAL(statisticsRequested()));
    QTest::mouseClick(window_.get(), Qt::LeftButton, Qt::NoModifier,
                      centre_of(card(QStringLiteral("homeWeekCard"))));
    QCOMPARE(requested.size(), 1);
}

// The entry opens its own book; the card around it opens nothing.
void HomeViewTest::a_click_on_a_recent_entry_opens_the_book() {
    add_book("first", 0.5, 30);
    add_book("second", 0.25, 60);
    NIRATAN_SETUP(create_page());

    const QList<QQuickItem*> entries = items_named(card(QStringLiteral("homeRecentlyAddedCard")),
                                                   QStringLiteral("homeRecentEntry"));
    QCOMPARE(entries.size(), 2);
    QQuickItem* entry = entries.first();
    const QString folder =
        entry->property("modelData").toMap().value(QStringLiteral("folder")).toString();
    QVERIFY(!folder.isEmpty());
    QSignalSpy opened(page_.get(), SIGNAL(bookOpened(QString)));
    QTest::mouseClick(window_.get(), Qt::LeftButton, Qt::NoModifier, centre_of(entry));
    QCOMPARE(opened.size(), 1);
    QCOMPARE(opened.first().first().toString(), folder);
}

void HomeViewTest::a_click_on_a_watching_entry_opens_the_video() {
    const QString path = add_resumable_video();
    QVERIFY(!path.isEmpty());
    NIRATAN_SETUP(create_page());

    QObject* video = page_->findChild<QObject*>(QStringLiteral("homeVideoLibraryModel"));
    QVERIFY(video);
    QUrl expected;
    QVERIFY(QMetaObject::invokeMethod(video, "openUrl", Q_RETURN_ARG(QUrl, expected),
                                      Q_ARG(QString, path)));
    QVERIFY(!expected.isEmpty());

    QQuickItem* entry = item_named(card(QStringLiteral("homeContinueWatchingCard")),
                                   QStringLiteral("homeWatchingEntry"));
    QVERIFY(entry);
    QSignalSpy opened(page_.get(), SIGNAL(videoOpened(QUrl, QUrl, bool)));
    QTest::mouseClick(window_.get(), Qt::LeftButton, Qt::NoModifier, centre_of(entry));
    QCOMPARE(opened.size(), 1);
    QCOMPARE(opened.first().at(0).toUrl(), expected);
    QCOMPARE(opened.first().at(2).toBool(), false);
}

// The card itself opens nothing while statistics are off.
void HomeViewTest::the_off_state_link_asks_for_settings() {
    NIRATAN_SETUP(create_page());

    QSignalSpy settings(page_.get(), SIGNAL(settingsRequested()));
    QSignalSpy statistics(page_.get(), SIGNAL(statisticsRequested()));
    QQuickItem* today = card(QStringLiteral("homeTodayCard"));
    QTest::mouseClick(
        window_.get(), Qt::LeftButton, Qt::NoModifier,
        today->mapToScene(QPointF(today->width() / 2, today->height() - 2)).toPoint());
    QCOMPARE(statistics.size(), 0);
    QTest::mouseClick(window_.get(), Qt::LeftButton, Qt::NoModifier,
                      centre_of(item_named(today, QStringLiteral("homeStatisticsSettingsLink"))));
    QCOMPARE(settings.size(), 1);
    QCOMPARE(statistics.size(), 0);
}

int main(int argc, char* argv[]) {
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    niratan::test::configure_qml_test_app();
    QGuiApplication::setQuitOnLastWindowClosed(false);
    HomeViewTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_home_view.moc"
