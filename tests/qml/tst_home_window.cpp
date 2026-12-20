// SPDX-License-Identifier: GPL-3.0-or-later
//
// The main window opens on Home,
// titled "Home"; the sidebar's first row is Home, a real click on a row and
// the Down key change the section; the page fits the default window; Home's
// Today card pushes the Statistics page on Home's own stack and its Back
// returns to Home; Continue reading opens the book in the reader window as
// the shelf does; Today's off-state link opens Settings on its Statistics
// form. Every interaction is real input on the real window.
//
// The view model singletons keep the data root they were created with, so
// one temporary root serves the whole executable and cleanup() empties it.

#include "../viewmodels/data_root.h"
#include "../viewmodels/setup_step.h"

#include "services/books/book_storage.h"
#include "services/storage/app_paths.h"
#include "../flows/epub_fixture.h"
#include "../support/qml_messages.h"
#include "../support/qml_test_app.h"
#include "../support/quick_items.h"
#include "../support/statistics_settings.h"

#include <QDir>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <filesystem>
#include <memory>

namespace {

using niratan::test::collect_qml_messages;
using niratan::test::find_type;
using niratan::test::g_previous_handler;
using niratan::test::item_named;
using niratan::test::shown;
using niratan::test::warnings_after;

constexpr int kHomeSection = 0;
constexpr int kBookshelfSection = 1;
constexpr int kSettingsSection = 4;

QPoint centre_of(QQuickItem* item) {
    return item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint();
}

// The first shown item whose class starts with `type` and whose `name`
// property is `value`.
QQuickItem* shown_with(QQuickItem* root, QLatin1StringView type, const char* name,
                       const QString& value) {
    if (QLatin1StringView(root->metaObject()->className()).startsWith(type) &&
        root->property(name).toString() == value && shown(root)) {
        return root;
    }
    for (QQuickItem* child : root->childItems()) {
        if (QQuickItem* found = shown_with(child, type, name, value)) {
            return found;
        }
    }
    return nullptr;
}

// A shown item whose class starts with `type`.
QQuickItem* shown_type(QQuickItem* root, QLatin1StringView type) {
    if (QLatin1StringView(root->metaObject()->className()).startsWith(type) && shown(root)) {
        return root;
    }
    for (QQuickItem* child : root->childItems()) {
        if (QQuickItem* found = shown_type(child, type)) {
            return found;
        }
    }
    return nullptr;
}

}  // namespace

class HomeWindowTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void cleanup();
    void the_window_opens_on_home();
    void sidebar_rows_and_keys_change_the_section();
    void home_fits_the_default_window();
    void today_pushes_statistics_and_back_returns_home();
    void continue_reading_opens_the_book_in_the_reader();
    void the_off_state_link_opens_the_statistics_settings();

   private:
    // MainWindow at its default size, shown, with Home's cards at rest.
    void open_window();
    QQuickItem* home_card(const QString& name) const;

    niratan::test::TempDataRoot root_;
    std::unique_ptr<QQmlApplicationEngine> engine_;
    QQuickWindow* window_ = nullptr;
};

void HomeWindowTest::initTestCase() {
    QVERIFY(root_.isValid());
    g_previous_handler = qInstallMessageHandler(collect_qml_messages);
}

void HomeWindowTest::cleanup() {
    engine_.reset();
    window_ = nullptr;
    QVERIFY(
        QDir(QString::fromStdString(niratan::storage::data_root().string())).removeRecursively());
}

void HomeWindowTest::open_window() {
    engine_ = std::make_unique<QQmlApplicationEngine>();
    QQmlComponent component(engine_.get());
    component.loadFromModule(QStringLiteral("Niratan"), QStringLiteral("MainWindow"));
    QVERIFY2(!component.isError(), qPrintable(component.errorString()));
    // No warm-up: a test that opens the reader creates its window on demand.
    QObject* object =
        component.createWithInitialProperties({{QStringLiteral("webWarmUpStarted"), true}});
    QVERIFY2(object, qPrintable(component.errorString()));
    object->setParent(engine_.get());
    window_ = qobject_cast<QQuickWindow*>(object);
    QVERIFY(window_);
    QVERIFY(QTest::qWaitForWindowExposed(window_));
    auto* content = window_->findChild<QQuickItem*>(QStringLiteral("windowContent"));
    QVERIFY(content);
    QTRY_COMPARE(content->property("openProgress").toReal(), 1.0);
    QQuickItem* reading = nullptr;
    QTRY_VERIFY((reading = home_card(QStringLiteral("homeContinueReadingCard"))) != nullptr);
    QTRY_COMPARE(reading->property("entranceOpacity").toReal(), 1.0);
    QQuickItem* week = home_card(QStringLiteral("homeWeekCard"));
    QVERIFY(week);
    QTRY_COMPARE(week->property("entranceOpacity").toReal(), 1.0);
    const QString warnings = warnings_after(QStringLiteral("MainWindow"));
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings));
}

QQuickItem* HomeWindowTest::home_card(const QString& name) const {
    QQuickItem* found = item_named(window_->contentItem(), name);
    return found && shown(found) ? found : nullptr;
}

void HomeWindowTest::the_window_opens_on_home() {
    NIRATAN_SETUP(open_window());

    QCOMPARE(window_->property("sectionIndex").toInt(), kHomeSection);
    QCOMPARE(window_->title(), QStringLiteral("Home"));
    QVERIFY(shown_type(window_->contentItem(), QLatin1StringView("HomePage")));
    QVERIFY(!shown_type(window_->contentItem(), QLatin1StringView("LibraryPage")));
}

void HomeWindowTest::sidebar_rows_and_keys_change_the_section() {
    NIRATAN_SETUP(open_window());
    QQuickItem* root = window_->contentItem();

    QQuickItem* bookshelf =
        shown_with(root, QLatin1StringView("SourceListRow"), "title", QStringLiteral("Bookshelf"));
    QVERIFY(bookshelf);
    QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, centre_of(bookshelf));
    QTRY_COMPARE(window_->property("sectionIndex").toInt(), kBookshelfSection);
    QTRY_VERIFY(shown_type(root, QLatin1StringView("LibraryPage")));
    QVERIFY(!shown_type(root, QLatin1StringView("HomePage")));

    QQuickItem* home =
        shown_with(root, QLatin1StringView("SourceListRow"), "title", QStringLiteral("Home"));
    QVERIFY(home);
    QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, centre_of(home));
    QTRY_COMPARE(window_->property("sectionIndex").toInt(), kHomeSection);
    QTRY_VERIFY(shown_type(root, QLatin1StringView("HomePage")));
    QCOMPARE(window_->title(), QStringLiteral("Home"));

    // The click left the keyboard on the sidebar list.
    QTest::keyClick(window_, Qt::Key_Down);
    QTRY_COMPARE(window_->property("sectionIndex").toInt(), kBookshelfSection);
    QTest::keyClick(window_, Qt::Key_Up);
    QTRY_COMPARE(window_->property("sectionIndex").toInt(), kHomeSection);
}

void HomeWindowTest::home_fits_the_default_window() {
    QVERIFY(niratan::test::write_statistics_settings(true, QStringLiteral("Off")));
    NIRATAN_SETUP(open_window());

    QQuickItem* page = shown_type(window_->contentItem(), QLatin1StringView("HomePage"));
    QVERIFY(page);
    const QRectF detail = page->mapRectToScene(page->boundingRect());
    QVERIFY(detail.right() <= window_->width());
    for (const QString& name : {QStringLiteral("homeContinueReadingCard"),
                                QStringLiteral("homeTodayCard"), QStringLiteral("homeWeekCard")}) {
        QQuickItem* card = home_card(name);
        QVERIFY2(card, qPrintable(name));
        const QRectF bounds = card->mapRectToScene(card->boundingRect());
        QVERIFY2(bounds.left() >= detail.left() && bounds.right() <= detail.right(),
                 qPrintable(name));
    }
}

void HomeWindowTest::today_pushes_statistics_and_back_returns_home() {
    QVERIFY(niratan::test::write_statistics_settings(true, QStringLiteral("Off")));
    NIRATAN_SETUP(open_window());
    QQuickItem* root = window_->contentItem();
    QQuickItem* stack = find_type(root, QLatin1StringView("SectionStack"));
    QVERIFY(stack);

    QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier,
                      centre_of(home_card(QStringLiteral("homeTodayCard"))));
    QTRY_COMPARE(stack->property("depth").toInt(), 2);
    QTRY_VERIFY(!stack->property("busy").toBool());
    QVERIFY(shown_type(root, QLatin1StringView("StatisticsPage")));
    QCOMPARE(window_->property("sectionIndex").toInt(), kHomeSection);

    QQuickItem* back = nullptr;
    QTRY_VERIFY((back = item_named(root, QStringLiteral("pageHeaderBack"))) != nullptr &&
                shown(back));
    QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, centre_of(back));
    QTRY_COMPARE(stack->property("depth").toInt(), 1);
    QTRY_VERIFY(!stack->property("busy").toBool());
    QVERIFY(shown_type(root, QLatin1StringView("HomePage")));
}

void HomeWindowTest::continue_reading_opens_the_book_in_the_reader() {
    const std::filesystem::path epub =
        std::filesystem::path(root_.path().toStdString()) / "home.epub";
    QVERIFY(niratan::test::write_epub(epub, "ホームの本", "あいうえおかきくけこ", "さしすせそ"));
    const niratan::books::BookStorage storage(niratan::storage::data_root());
    const auto imported = storage.import_book(epub.string());
    QVERIFY2(imported.book.has_value(), imported.error.c_str());
    const std::string folder = imported.book->folder;
    niratan::books::Bookmark bookmark;
    bookmark.progress = 0.5;
    bookmark.character_count = 7;
    bookmark.last_modified = niratan::books::reference_now() - 60.0;
    QVERIFY(storage.save_bookmark(folder, bookmark));
    NIRATAN_SETUP(open_window());

    QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier,
                      centre_of(home_card(QStringLiteral("homeContinueReadingCard"))));
    QQuickWindow* reader = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT(
        (reader = window_->findChild<QQuickWindow*>(QStringLiteral("readerWindow"))) != nullptr,
        20000);
    QTRY_VERIFY(reader->isVisible());
    QVERIFY(QTest::qWaitForWindowExposed(reader));
    QObject* model = engine_->singletonInstance<QObject*>(QStringLiteral("Niratan"),
                                                          QStringLiteral("ReaderViewModel"));
    QVERIFY(model);
    QCOMPARE(model->property("bookFolder").toString(), QString::fromStdString(folder));
    reader->close();
}

// Settings opens on its Statistics form; another way in keeps Appearance.
void HomeWindowTest::the_off_state_link_opens_the_statistics_settings() {
    NIRATAN_SETUP(open_window());
    QQuickItem* root = window_->contentItem();
    QQuickItem* link = item_named(home_card(QStringLiteral("homeTodayCard")),
                                  QStringLiteral("homeStatisticsSettingsLink"));
    QVERIFY(link && shown(link));

    QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, centre_of(link));
    QTRY_COMPARE(window_->property("sectionIndex").toInt(), kSettingsSection);
    QQuickItem* page = item_named(root, QStringLiteral("settingsPage"));
    QQuickItem* rail = item_named(root, QStringLiteral("settingsColumn"));
    QVERIFY(page && rail);
    QTRY_COMPARE(rail->property("selected").toInt(), page->property("statisticsSection").toInt());
    QTRY_VERIFY(item_named(root, QStringLiteral("settings-statistics")) != nullptr);

    window_->setProperty("sectionIndex", kHomeSection);
    window_->setProperty("sectionIndex", kSettingsSection);
    QTRY_COMPARE(rail->property("selected").toInt(), page->property("appearanceSection").toInt());
}

int main(int argc, char* argv[]) {
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    niratan::test::configure_qml_test_app();
    QGuiApplication::setQuitOnLastWindowClosed(false);
    HomeWindowTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_home_window.moc"
