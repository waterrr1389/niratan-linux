// SPDX-License-Identifier: GPL-3.0-or-later
//
// Drag reordering wiring for the bookshelf. Real pointer input drives the
// page: a custom shelf row moves in small steps, and a book card moves in the
// main window with a mouse or a touchpad, and by one place on a scrolled shelf.

#include "models/books/book.h"
#include "services/books/book_storage.h"
#include "services/storage/app_paths.h"
#include "viewmodels/library/library_view_model.h"

#include "views/dictionary/audio_scheme_handler.h"
#include "views/reader/reader_scheme_handler.h"

#include "../viewmodels/data_root.h"
#include "library_page_fixture.h"
#include "../support/quick_items.h"
#include "../support/qml_messages.h"

#include <QGuiApplication>
#include <QMouseEvent>
#include <QPointingDevice>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QStyleHints>
#include <QUrl>
#include <QTest>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

using niratan::test::collect_qml_messages;
using niratan::test::g_previous_handler;
using niratan::test::g_warnings;

using niratan::test::visual_items;

QQuickItem* item_named(QQuickItem* page, const QString& name, const QString& title) {
    for (QQuickItem* item : visual_items(page)) {
        if (item->objectName() == name && item->property("title").toString() == title) {
            return item;
        }
    }
    return nullptr;
}

QPoint center(const QQuickItem* item) {
    return item->mapToScene(item->boundingRect().center()).toPoint();
}

void add_book(const niratan::books::BookStorage& storage, const std::string& folder) {
    niratan::books::BookMetadata book;
    book.id = folder;
    book.folder = folder;
    book.title = folder;
    book.character_count = 1000;
    QVERIFY(storage.save_metadata(book));
    niratan::books::Bookmark bookmark;
    bookmark.progress = 0.2;
    bookmark.character_count = 200;
    QVERIFY(storage.save_bookmark(folder, bookmark));
}

}  // namespace

class LibraryDragTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void a_shelf_row_drags_in_small_steps();
    void a_book_drags_in_the_main_window_data();
    void a_book_drags_in_the_main_window();
    void a_book_drags_by_one_place_on_a_scrolled_shelf_data();
    void a_book_drags_by_one_place_on_a_scrolled_shelf();
};

void LibraryDragTest::initTestCase() {
    g_previous_handler = qInstallMessageHandler(collect_qml_messages);
}

// A press on a custom shelf row dragged in small steps past the next row moves
// that shelf there, without selecting or renaming anything; a click on a row
// still selects it.
void LibraryDragTest::a_shelf_row_drags_in_small_steps() {
    using niratan::books::BookShelf;
    using niratan::books::BookStorage;
    using niratan::viewmodels::LibraryViewModel;
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const BookStorage storage(niratan::storage::data_root());
    add_book(storage, "Alpha");
    const BookShelf first{"First", {"Alpha"}};
    const BookShelf second{"Second", {}};
    const BookShelf third{"Third", {}};
    QVERIFY(storage.save_shelves({first, second, third}));

    niratan::test::LibraryPageWindow fixture;
    NIRATAN_SETUP(fixture.create());
    QQuickWindow& window = fixture.window;
    QQuickItem* page = fixture.page;
    LibraryViewModel* model = fixture.model;
    auto* column = page->findChild<QObject*>(QStringLiteral("libraryShelfColumn"));
    QVERIFY(column);
    NIRATAN_SETUP(fixture.show());

    const auto row = [page](const QString& title) {
        return item_named(page, QStringLiteral("libraryCustomShelfRow"), title);
    };
    const auto names = [model] {
        QStringList result;
        for (const QVariant& shelf : model->shelves()) {
            result.append(shelf.toMap().value(QStringLiteral("name")).toString());
        }
        return result;
    };
    model->setSelectedShelf(QStringLiteral("shelf:Third"));
    QTRY_VERIFY(row(QStringLiteral("First")) && row(QStringLiteral("Second")) &&
                row(QStringLiteral("Third")));
    QTRY_VERIFY(column->property("shelfDraggingEnabled").toBool());
    QCOMPARE(names(), (QStringList{"First", "Second", "Third"}));
    QSignalSpy renamed(column, SIGNAL(editingShelfChanged()));

    // First, dragged into the lower half of Second, lands after Second.
    const QPointF from = center(row(QStringLiteral("First")));
    const QQuickItem* target = row(QStringLiteral("Second"));
    const QPointF to = target->mapToScene(QPointF(target->width() / 2, target->height() * 0.8));
    QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, from.toPoint());
    for (int step = 1; step <= 30; ++step) {
        QTest::mouseMove(&window, (from + (to - from) * (step / 30.0)).toPoint());
    }
    QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, to.toPoint());
    QTRY_COMPARE(names(), (QStringList{"Second", "First", "Third"}));
    const std::vector<BookShelf> moved{second, first, third};
    QCOMPARE(storage.load_shelves(), moved);
    QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval() + 50);
    QCOMPARE(model->selected_shelf(), QStringLiteral("shelf:Third"));
    QCOMPARE(column->property("editingShelf").toString(), QString());
    QCOMPARE(renamed.count(), 0);

    // A plain click still selects the row it lands on.
    QTRY_VERIFY(row(QStringLiteral("Second")));
    QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier,
                      center(row(QStringLiteral("Second"))));
    QTRY_COMPARE(model->selected_shelf(), QStringLiteral("shelf:Second"));
    QCOMPARE(storage.load_shelves(), moved);
    QTest::qWait(50);
    QVERIFY2(g_warnings.isEmpty(), qPrintable(g_warnings.join('\n')));
}

// In the app the page sits in MainWindow; a drag there moves the book in the
// many small steps a real pointer sends. On Wayland a laptop's touchpad
// reports itself as a touchpad rather than a mouse, and drags the same way.
void LibraryDragTest::a_book_drags_in_the_main_window_data() {
    QTest::addColumn<int>("type");
    QTest::newRow("mouse") << int(QInputDevice::DeviceType::Mouse);
    QTest::newRow("touchpad") << int(QInputDevice::DeviceType::TouchPad);
}

void LibraryDragTest::a_book_drags_in_the_main_window() {
    QFETCH(int, type);
    using niratan::books::BookStorage;
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const BookStorage storage(niratan::storage::data_root());
    for (const std::string folder : {"Alpha", "Beta", "Gamma"}) {
        add_book(storage, folder);
    }
    QVERIFY(storage.save_book_order({"Alpha", "Beta", "Gamma"}));

    QQmlApplicationEngine engine;
    engine.loadFromModule(QStringLiteral("Niratan"), QStringLiteral("MainWindow"));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst());
    QVERIFY(window != nullptr);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    window->setProperty("sectionIndex", 1);
    QQuickItem* content = window->contentItem();
    const auto card = [content](const QString& title) {
        return item_named(content, QStringLiteral("libraryBookCard"), title);
    };
    QTRY_VERIFY(card(QStringLiteral("Alpha")) && card(QStringLiteral("Beta")));

    static QPointingDevice mouse(
        QStringLiteral("test mouse"), 9001, QInputDevice::DeviceType::Mouse,
        QPointingDevice::PointerType::Generic, QInputDevice::Capability::Position, 1, 3);
    static QPointingDevice touchpad(
        QStringLiteral("test touchpad"), 9002, QInputDevice::DeviceType::TouchPad,
        QPointingDevice::PointerType::Finger, QInputDevice::Capability::Position, 1, 3);
    const QPointingDevice* device =
        type == int(QInputDevice::DeviceType::TouchPad) ? &touchpad : &mouse;
    const auto send = [window, device](QEvent::Type event_type, QPointF position,
                                       Qt::MouseButtons buttons) {
        const Qt::MouseButton button =
            event_type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent event(event_type, position, position, window->mapToGlobal(position), button,
                          buttons, Qt::NoModifier, device);
        QGuiApplication::sendEvent(window, &event);
    };

    // Across Beta to Gamma in one gesture: the drag lasts until the release.
    const std::vector<std::string> reordered{"Beta", "Gamma", "Alpha"};
    const QPointF from = center(card(QStringLiteral("Alpha")));
    const QPointF to = center(card(QStringLiteral("Gamma")));
    send(QEvent::MouseButtonPress, from, Qt::LeftButton);
    for (int i = 1; i <= 80; ++i) {
        send(QEvent::MouseMove, from + (to - from) * i / 80, Qt::LeftButton);
        QTest::qWait(5);
        if (i > 10) {
            const QQuickItem* alpha = card(QStringLiteral("Alpha"));
            QVERIFY2(alpha && alpha->property("dragSource").toBool(),
                     qPrintable(QStringLiteral("the drag ended at step %1").arg(i)));
        }
    }
    QTRY_COMPARE(storage.load_book_order(), reordered);
    // Still held, back to where Alpha started: the swaps undo.
    for (int i = 1; i <= 80; ++i) {
        send(QEvent::MouseMove, to + (from - to) * i / 80, Qt::LeftButton);
        QTest::qWait(5);
    }
    send(QEvent::MouseButtonRelease, from, Qt::NoButton);
    const std::vector<std::string> restored{"Alpha", "Beta", "Gamma"};
    QTRY_COMPARE(storage.load_book_order(), restored);

    // Alpha onto its neighbour Beta and, still held, straight back.
    const QPointF next = center(card(QStringLiteral("Beta")));
    send(QEvent::MouseButtonPress, from, Qt::LeftButton);
    for (int i = 1; i <= 40; ++i) {
        send(QEvent::MouseMove, from + (next - from) * i / 40, Qt::LeftButton);
        QTest::qWait(5);
    }
    const std::vector<std::string> swapped{"Beta", "Alpha", "Gamma"};
    QTRY_COMPARE(storage.load_book_order(), swapped);
    for (int i = 1; i <= 40; ++i) {
        send(QEvent::MouseMove, next + (from - next) * i / 40, Qt::LeftButton);
        QTest::qWait(5);
    }
    send(QEvent::MouseButtonRelease, from, Qt::NoButton);
    QTRY_COMPARE(storage.load_book_order(), restored);
}

// The first move of a drag changes the sort to Manual. Whether that shows the
// same order or another one, only the dragged book moves, next to the book it
// was dragged onto.
void LibraryDragTest::a_book_drags_by_one_place_on_a_scrolled_shelf_data() {
    QTest::addColumn<bool>("reversed");
    QTest::newRow("Manual as shown") << false;
    QTest::newRow("Manual in another order") << true;
}

void LibraryDragTest::a_book_drags_by_one_place_on_a_scrolled_shelf() {
    QFETCH(bool, reversed);
    using niratan::books::BookStorage;
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const BookStorage storage(niratan::storage::data_root());
    std::vector<std::string> order;
    for (int number = 10; number < 70; ++number) {
        order.push_back("Book " + std::to_string(number));
        add_book(storage, order.back());
    }
    std::vector<std::string> stored = order;
    if (reversed) {
        std::ranges::reverse(stored);
    }
    QVERIFY(storage.save_book_order(stored));

    niratan::test::LibraryPageWindow fixture;
    NIRATAN_SETUP(fixture.create());
    fixture.model->setSortOption(1);
    NIRATAN_SETUP(fixture.show());
    QQuickWindow& window = fixture.window;
    auto* grid = fixture.page->findChild<QQuickItem*>(QStringLiteral("libraryBookGrid"));
    QVERIFY(grid);
    const qreal scrolled = 3 * grid->property("cellHeight").toReal();
    grid->setProperty("contentY", scrolled);

    // Two neighbours in one row, whole in the view.
    const int columns = int(grid->width() / grid->property("cellWidth").toReal());
    QVERIFY(columns > 1);
    const std::size_t moved = std::size_t(4 * columns);
    const auto card = [&](std::size_t index) {
        return item_named(fixture.page, QStringLiteral("libraryBookCard"),
                          QString::fromStdString(order[index]));
    };
    QTRY_VERIFY(card(moved) && card(moved + 1));
    const QPointF from = center(card(moved));
    const QPointF to = center(card(moved + 1));
    QVERIFY(QRectF(grid->mapToScene({}), grid->size()).contains(from));

    QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, from.toPoint());
    for (int step = 1; step <= 40; ++step) {
        QTest::mouseMove(&window, (from + (to - from) * (step / 40.0)).toPoint());
        QTest::qWait(5);
    }
    QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, to.toPoint());

    std::iter_swap(std::ranges::find(stored, order[moved]),
                   std::ranges::find(stored, order[moved + 1]));
    QTRY_COMPARE(fixture.model->sort_option(), 2);
    QCOMPARE(storage.load_book_order(), stored);
    QCOMPARE(grid->property("contentY").toReal(), scrolled);
}

int main(int argc, char* argv[]) {
    niratan::ui::register_popup_url_schemes();
    niratan::ui::register_reader_url_schemes();
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("NiratanTest"));
    QGuiApplication::setOrganizationName(QStringLiteral("niratan"));
    QQuickStyle::setStyle(QStringLiteral("NiratanStyle"));

    LibraryDragTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_library_drag.moc"
