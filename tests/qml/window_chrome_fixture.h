// SPDX-License-Identifier: GPL-3.0-or-later
//
// Shared setup for the window chrome tests (tst_window_chrome): the
// NIRATAN_SYSTEM_TITLEBAR switch for one test, the frame's sizes from the
// theme, real drags and settling, and the points the tests press: the empty
// space of the main window's toolbar row found from its items, the resize
// band's edges and corners, and the reader's and video's top strip. Helpers
// that check a step with the test's own assertions are called through
// NIRATAN_SETUP so a failed step ends the test.

#pragma once

#include "setup_step.h"
#include "video_window_fixture.h"

#include "../support/quick_items.h"
#include "../support/shell_windows.h"

#include <QAccessible>
#include <QByteArray>
#include <QColor>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QLatin1StringView>
#include <QList>
#include <QMetaObject>
#include <QObject>
#include <QPoint>
#include <QPointF>
#include <QQmlApplicationEngine>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRectF>
#include <QSignalSpy>
#include <QString>
#include <QStringList>
#include <QStyleHints>
#include <QTest>
#include <QVariant>
#include <QWindow>

#include <functional>
#include <optional>

namespace niratan::test::chrome {

inline constexpr const char* kSwitch = "NIRATAN_SYSTEM_TITLEBAR";
inline const QString kBook = QStringLiteral("book");

// Sets NIRATAN_SYSTEM_TITLEBAR (or unsets it for nullopt) for one test and
// restores what was there before.
class TitleBarSwitch {
   public:
    explicit TitleBarSwitch(const std::optional<QByteArray>& value)
        : had_(qEnvironmentVariableIsSet(kSwitch)), previous_(qgetenv(kSwitch)) {
        if (value) {
            qputenv(kSwitch, *value);
        } else {
            qunsetenv(kSwitch);
        }
    }
    TitleBarSwitch(const TitleBarSwitch&) = delete;
    TitleBarSwitch& operator=(const TitleBarSwitch&) = delete;
    ~TitleBarSwitch() {
        if (had_) {
            qputenv(kSwitch, previous_);
        } else {
            qunsetenv(kSwitch);
        }
    }

   private:
    bool had_;
    QByteArray previous_;
};

inline int theme_int(QQmlEngine& engine, const char* name) {
    QObject* theme =
        engine.singletonInstance<QObject*>(QStringLiteral("Niratan"), QStringLiteral("Theme"));
    return theme != nullptr ? theme->property(name).toInt() : 0;
}

// The sizes the frame is drawn from; zero when a token is missing.
struct ChromeMetrics {
    int toolbar = 0;
    int strip = 0;
    int band = 0;
    int corner = 0;
};

inline void read_metrics(QQmlEngine& engine, ChromeMetrics& metrics) {
    metrics.toolbar = theme_int(engine, "sourceListToolbarHeight");
    metrics.strip = theme_int(engine, "windowTitleBarHeight");
    metrics.band = theme_int(engine, "windowResizeBand");
    metrics.corner = theme_int(engine, "windowResizeCorner");
    QVERIFY(metrics.toolbar > 0);
    QVERIFY2(metrics.strip > 0, "Theme.windowTitleBarHeight is missing");
    QVERIFY2(metrics.band > 0, "Theme.windowResizeBand is missing");
    QVERIFY2(metrics.corner > 0, "Theme.windowResizeCorner is missing");
}

inline QPoint scene_point(const QQuickItem* item, QPointF local) {
    return item->mapToScene(local).toPoint();
}

inline bool fully_opaque(const QQuickItem* item) {
    for (const QQuickItem* at = item; at != nullptr; at = at->parentItem()) {
        if (at->opacity() < 1.0) {
            return false;
        }
    }
    return true;
}

// Waits until the item is drawn at full opacity and stays in place, so a
// spring or transition that moves it has settled before a point is taken.
inline bool settle(const QQuickItem* item) {
    if (item == nullptr) {
        return false;
    }
    const auto rect = [item] { return QRectF(item->mapToScene(QPointF(0, 0)), item->size()); };
    QRectF previous = rect();
    int steady = 0;
    for (int attempt = 0; attempt < 150 && steady < 3; ++attempt) {
        QTest::qWait(40);
        const QRectF current = rect();
        steady = current == previous && fully_opaque(item) ? steady + 1 : 0;
        previous = current;
    }
    return steady >= 3;
}

// A press, six small moves along `direction` together well past the drag
// threshold, and a release.
inline void drag(QWindow* window, QPoint from, QPoint direction) {
    const int step = QGuiApplication::styleHints()->startDragDistance() / 3 + 2;
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
    QPoint at = from;
    for (int move = 0; move < 6; ++move) {
        at += direction * step;
        QTest::mouseMove(window, at);
    }
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, at);
}

inline int requests_after_drag(QWindow* window, QSignalSpy& spy, QPoint from, QPoint direction) {
    const auto before = spy.count();
    drag(window, from, direction);
    return int(spy.count() - before);
}

inline QPoint center_of(const QQuickItem* item) {
    return scene_point(item, QPointF(item->width() / 2, item->height() / 2));
}

inline QQuickItem* visible_with_symbol(QQuickItem* root, const QString& symbol) {
    for (QQuickItem* item : visual_items(root)) {
        if (item->isVisible() && item->property("symbol").toString() == symbol) {
            return item;
        }
    }
    return nullptr;
}

inline QQuickItem* visible_text(QQuickItem* root, const QString& text) {
    for (QQuickItem* item : visual_items(root)) {
        if (item->isVisible() && item->property("text").toString() == text &&
            item->property("contentWidth").isValid()) {
            return item;
        }
    }
    return nullptr;
}

// The middle of the room a label leaves after its text, at its vertical
// centre: empty title-row space.
inline void after_text(const QQuickItem* label, QPoint& point) {
    QVERIFY(label != nullptr);
    const qreal text = label->property("contentWidth").toReal();
    const qreal middle = label->height() / 2;
    const QPoint start = scene_point(label, QPointF(text, middle));
    const QPoint end = scene_point(label, QPointF(label->width(), middle));
    QVERIFY2(end.x() - start.x() > 8, "no room after the title text");
    point = QPoint((start.x() + end.x()) / 2, start.y());
}

// The middle of the gap between the right edge of `left` and the left edge of
// `right`, at height y.
inline void between(const QQuickItem* left, const QQuickItem* right, int y, QPoint& point) {
    QVERIFY(left != nullptr);
    QVERIFY(right != nullptr);
    const int start = scene_point(left, QPointF(left->width(), 0)).x();
    const int end = scene_point(right, QPointF(0, 0)).x();
    QVERIFY2(end - start > 8, "no room between the toolbar items");
    point = QPoint((start + end) / 2, y);
}

inline void show_section(QQuickWindow* window, int section) {
    window->setProperty("sectionIndex", section);
    QTRY_COMPARE(window->property("sectionIndex").toInt(), section);
}

// The empty space in the main window's toolbar row, one point per place a
// user can grab, each taken while its page is shown and at rest. `check`
// runs at each point; places are visited in a fixed order across the
// sections, ending on Settings.
using PointCheck = std::function<void(const char* place, QPoint point)>;

inline void visit_toolbar_points(QQuickWindow* window, const ChromeMetrics& metrics,
                                 const PointCheck& check) {
    QQuickItem* root = window->contentItem();
    const int row = metrics.toolbar / 2;
    QPoint point;

    // The sidebar column's top row, left of its toggle.
    show_section(window, 1);
    QQuickItem* toggle = nullptr;
    QTRY_VERIFY((toggle = visible_with_symbol(root, QStringLiteral("sidebar.leading"))) != nullptr);
    QVERIFY(settle(toggle));
    check("sidebar row", QPoint(scene_point(toggle, QPointF(0, 0)).x() / 2, row));
    if (QTest::currentTestFailed()) {
        return;
    }

    // The Bookshelf toolbar between the search field and the trailing group.
    QQuickItem* search = nullptr;
    QTRY_VERIFY((search = item_named(root, QStringLiteral("librarySearchBar"))) != nullptr);
    QQuickItem* select = item_named(root, QStringLiteral("selectBooksButton"));
    QVERIFY(select != nullptr);
    QVERIFY(settle(search));
    between(search, select->parentItem(), row, point);
    if (QTest::currentTestFailed()) {
        return;
    }
    check("bookshelf toolbar", point);
    if (QTest::currentTestFailed()) {
        return;
    }

    // The shelf sidebar's title row, right of its title.
    QQuickItem* shelves = item_named(root, QStringLiteral("libraryShelfColumn"));
    QVERIFY(shelves != nullptr);
    after_text(find_type(shelves, QLatin1StringView("SourceListTitle")), point);
    if (QTest::currentTestFailed()) {
        return;
    }
    check("shelf title row", point);
    if (QTest::currentTestFailed()) {
        return;
    }

    // The Statistics header between its title and its trailing slot.
    QQuickItem* library = find_type(root, QLatin1StringView("LibraryPage"));
    QVERIFY(library != nullptr);
    QVERIFY(QMetaObject::invokeMethod(library, "statisticsRequested"));
    QQuickItem* header = nullptr;
    QTRY_VERIFY((header = item_named(root, QStringLiteral("statisticsHeader"))) != nullptr);
    // The push slides on animators, which write the page's x only when they
    // end: wait for the stack itself to finish.
    QQuickItem* stack = find_type(root, QLatin1StringView("SectionStack"));
    QVERIFY(stack != nullptr);
    QTRY_VERIFY(!stack->property("busy").toBool());
    QVERIFY(settle(header));
    after_text(visible_text(header, QStringLiteral("Statistics")), point);
    if (QTest::currentTestFailed()) {
        return;
    }
    check("statistics header", point);
    if (QTest::currentTestFailed()) {
        return;
    }

    // The Dictionary toolbar row before the search field.
    show_section(window, 2);
    QQuickItem* dictionary = nullptr;
    QTRY_VERIFY((dictionary = find_type(root, QLatin1StringView("DictionaryPage"))) != nullptr);
    QQuickItem* field = item_named(dictionary, QStringLiteral("searchBar"));
    QVERIFY(field != nullptr);
    QVERIFY(settle(field));
    const int pageStart = scene_point(dictionary, QPointF(0, 0)).x();
    const int barStart = scene_point(field, QPointF(0, 0)).x();
    QVERIFY2(barStart - pageStart > 8, "no room before the search field");
    check("dictionary toolbar", QPoint((pageStart + barStart) / 2, row));
    if (QTest::currentTestFailed()) {
        return;
    }

    // The Video toolbar between the search field and the trailing controls.
    show_section(window, 3);
    QQuickItem* videoToolbar = nullptr;
    QTRY_VERIFY((videoToolbar = find_type(root, QLatin1StringView("VideoLibraryToolbar"))) !=
                nullptr);
    QQuickItem* videoSearch = item_named(videoToolbar, QStringLiteral("searchBar"));
    QQuickItem* sort = item_named(videoToolbar, QStringLiteral("sortButton"));
    QVERIFY(videoSearch != nullptr);
    QVERIFY(sort != nullptr);
    QVERIFY(settle(videoSearch));
    between(videoSearch, sort->parentItem(), center_of(videoSearch).y(), point);
    if (QTest::currentTestFailed()) {
        return;
    }
    check("video toolbar", point);
    if (QTest::currentTestFailed()) {
        return;
    }

    // The Settings rail's title row, right of its title.
    show_section(window, 4);
    QQuickItem* title = nullptr;
    QTRY_VERIFY((title = item_named(root, QStringLiteral("settingsTitle"))) != nullptr &&
                title->isVisible());
    QVERIFY(settle(title));
    after_text(title, point);
    if (QTest::currentTestFailed()) {
        return;
    }
    check("settings title row", point);
}

// The point on the Bookshelf toolbar between the search field and the
// trailing group, with the shelf shown and at rest.
inline void bookshelf_gap(QQuickWindow* window, const ChromeMetrics& metrics, QPoint& point) {
    show_section(window, 1);
    QQuickItem* search = nullptr;
    QTRY_VERIFY((search = item_named(window->contentItem(), QStringLiteral("librarySearchBar"))) !=
                nullptr);
    QQuickItem* select = item_named(window->contentItem(), QStringLiteral("selectBooksButton"));
    QVERIFY(select != nullptr);
    QVERIFY(settle(search));
    between(search, select->parentItem(), metrics.toolbar / 2, point);
}

// The resize band's places: the four edges' midpoints, the four corners, and
// a point along each adjoining edge inside a corner's reach.
struct EdgePlace {
    const char* name;
    int edges;
    Qt::CursorShape cursor;
    // 0: the edge's midpoint or the corner square; 1: along the horizontal
    // edge inside the corner's reach; 2: along the vertical edge.
    int along;
};

inline const QList<EdgePlace>& edge_places() {
    static const QList<EdgePlace> places{
        {"left", Qt::LeftEdge, Qt::SizeHorCursor, 0},
        {"right", Qt::RightEdge, Qt::SizeHorCursor, 0},
        {"top", Qt::TopEdge, Qt::SizeVerCursor, 0},
        {"bottom", Qt::BottomEdge, Qt::SizeVerCursor, 0},
        {"top left", Qt::TopEdge | Qt::LeftEdge, Qt::SizeFDiagCursor, 0},
        {"top right", Qt::TopEdge | Qt::RightEdge, Qt::SizeBDiagCursor, 0},
        {"bottom left", Qt::BottomEdge | Qt::LeftEdge, Qt::SizeBDiagCursor, 0},
        {"bottom right", Qt::BottomEdge | Qt::RightEdge, Qt::SizeFDiagCursor, 0},
        {"top edge near top left", Qt::TopEdge | Qt::LeftEdge, Qt::SizeFDiagCursor, 1},
        {"left edge near top left", Qt::TopEdge | Qt::LeftEdge, Qt::SizeFDiagCursor, 2},
        {"bottom edge near bottom right", Qt::BottomEdge | Qt::RightEdge, Qt::SizeFDiagCursor, 1},
        {"right edge near top right", Qt::TopEdge | Qt::RightEdge, Qt::SizeBDiagCursor, 2},
    };
    return places;
}

inline QPoint edge_point(const QWindow* window, const ChromeMetrics& metrics,
                         const EdgePlace& place) {
    const int near = metrics.band / 2;
    const int reach = metrics.band + metrics.corner / 2;
    int x = window->width() / 2;
    int y = window->height() / 2;
    if (place.edges & Qt::LeftEdge) {
        x = place.along == 1 ? reach : near;
    }
    if (place.edges & Qt::RightEdge) {
        x = window->width() - 1 - (place.along == 1 ? reach : near);
    }
    if (place.edges & Qt::TopEdge) {
        y = place.along == 2 ? reach : near;
    }
    if (place.edges & Qt::BottomEdge) {
        y = window->height() - 1 - (place.along == 2 ? reach : near);
    }
    return QPoint(x, y);
}

inline QPoint inward(const EdgePlace& place) {
    const int x = (place.edges & Qt::LeftEdge) ? 1 : (place.edges & Qt::RightEdge) ? -1 : 0;
    const int y = (place.edges & Qt::TopEdge) ? 1 : (place.edges & Qt::BottomEdge) ? -1 : 0;
    return QPoint(x, y);
}

// The top strip's middle and the point just below it.
inline QPoint strip_point(const QWindow* window, const ChromeMetrics& metrics) {
    return QPoint(window->width() / 2, metrics.strip / 2);
}

inline QPoint below_strip(const QWindow* window, const ChromeMetrics& metrics) {
    return QPoint(window->width() / 2, metrics.strip + metrics.strip / 2);
}

inline void wait_for_window(QQuickWindow* main, const QString& name, QQuickWindow*& window) {
    QVERIFY((window = shell_window(main, name)) != nullptr);
}

inline void show_window(QQuickWindow* window) {
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window));
}

inline void wait_for_visibility(QWindow* window, QWindow::Visibility visibility) {
    QTRY_COMPARE(window->visibility(), visibility);
}

// Opens the stored book through the shell and returns the shown reader window.
inline void open_book(QQuickWindow* main, QQuickWindow*& reader) {
    NIRATAN_SETUP(wait_for_window(main, QStringLiteral("readerWindow"), reader));
    QVERIFY(QMetaObject::invokeMethod(main, "openReader", Q_ARG(QVariant, QVariant(kBook))));
    QTRY_VERIFY(reader->isVisible());
    QVERIFY(QTest::qWaitForWindowExposed(reader));
}

// The move and resize requests of one window, counted per drag.
struct Requests {
    explicit Requests(QWindow* target)
        : window(target), moves(target, SIGNAL(systemMoveRequested())),
          resizes(target, SIGNAL(systemResizeRequested(int))) {}

    bool valid() const { return moves.isValid() && resizes.isValid(); }
    int moves_after(QPoint from, QPoint direction) {
        return requests_after_drag(window, moves, from, direction);
    }
    int resizes_after(QPoint from, QPoint direction) {
        return requests_after_drag(window, resizes, from, direction);
    }

    QWindow* window;
    QSignalSpy moves;
    QSignalSpy resizes;
};

// One test's shell: the switch as the test sets it (unset by default), then
// MainWindow loaded and exposed, the frame's sizes and its requests.
struct Shell {
    explicit Shell(const std::optional<QByteArray>& value = std::nullopt) : titleBar(value) {}

    TitleBarSwitch titleBar;
    QQmlApplicationEngine engine;
    QQuickWindow* main = nullptr;
    ChromeMetrics metrics;
    std::optional<Requests> requests;
};

inline void open_shell(Shell& shell) {
    NIRATAN_SETUP(show_main_window(shell.engine, shell.main));
    NIRATAN_SETUP(read_metrics(shell.engine, shell.metrics));
    shell.requests.emplace(shell.main);
    QVERIFY(shell.requests->valid());
}

// The shell opened on the Bookshelf with its toolbar gap.
inline void open_shell_at_gap(Shell& shell, QPoint& gap) {
    NIRATAN_SETUP(open_shell(shell));
    bookshelf_gap(shell.main, shell.metrics, gap);
}

// A drag at each empty place of the toolbar row asks for `moves` moves.
inline void drag_toolbar_points(Shell& shell, int moves) {
    Requests& requests = *shell.requests;
    visit_toolbar_points(shell.main, shell.metrics, [&](const char* place, QPoint at) {
        QVERIFY2(requests.moves_after(at, QPoint(1, 0)) == moves, place);
    });
}

// Opens a clip of the video fixture from the shell's Video section and finds
// its player page.
inline void open_video(Shell& shell, const QString& clip, QQuickWindow*& video,
                       QQuickItem*& player) {
    video = open_clip(shell.main, clip);
    QVERIFY(video != nullptr);
    NIRATAN_SETUP(wait_for_player(video, player));
}

// No drag inward from any edge or corner asks for a resize.
inline void no_resize_at_edges(Requests& requests, const ChromeMetrics& metrics) {
    for (const EdgePlace& place : edge_places()) {
        QVERIFY2(
            requests.resizes_after(edge_point(requests.window, metrics, place), inward(place)) == 0,
            place.name);
    }
}

// A click, then a double-click interval so the next press starts afresh.
inline void click_and_wait(QWindow* window, QPoint point) {
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point);
    QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval());
}

// The window buttons: minimise, maximise/restore and close, leading to
// trailing, found by objectName in one window.
inline const QStringList& window_button_names() {
    static const QStringList names{QStringLiteral("windowMinimizeButton"),
                                   QStringLiteral("windowMaximizeButton"),
                                   QStringLiteral("windowCloseButton")};
    return names;
}

inline QQuickItem* window_button(QQuickWindow* window, const QString& name) {
    return item_named(window->contentItem(), name);
}

// The opacity the item is drawn with: its own times every ancestor's.
inline qreal drawn_opacity(const QQuickItem* item) {
    qreal opacity = 1.0;
    for (const QQuickItem* at = item; at != nullptr; at = at->parentItem()) {
        opacity *= at->opacity();
    }
    return opacity;
}

// Shown: there, visible, enabled and drawn fully opaque.
inline bool button_shown(const QQuickItem* item) {
    return item != nullptr && item->isVisible() && item->isEnabled() && item->width() > 0 &&
        drawn_opacity(item) == 1.0;
}

// Hidden: absent, invisible, or drawn fully transparent.
inline bool button_hidden(const QQuickItem* item) {
    return item == nullptr || !item->isVisible() || drawn_opacity(item) == 0.0;
}

inline void wait_buttons_shown(QQuickWindow* window) {
    for (const QString& name : window_button_names()) {
        QTRY_VERIFY2(button_shown(window_button(window, name)),
                     qPrintable(window->objectName() + QLatin1Char(' ') + name));
    }
}

inline void wait_buttons_hidden(QQuickWindow* window) {
    for (const QString& name : window_button_names()) {
        QTRY_VERIFY2(button_hidden(window_button(window, name)),
                     qPrintable(window->objectName() + QLatin1Char(' ') + name));
    }
}

inline QRectF scene_rect(const QQuickItem* item) {
    return QRectF(item->mapToScene(QPointF(0, 0)), item->size());
}

// The three buttons' scene rectangle, empty when one is missing.
inline QRectF window_buttons_rect(QQuickWindow* window) {
    QRectF rect;
    for (const QString& name : window_button_names()) {
        const QQuickItem* button = window_button(window, name);
        if (button == nullptr) {
            return {};
        }
        rect = rect.united(scene_rect(button));
    }
    return rect;
}

inline bool inside_window_buttons(const QQuickItem* item) {
    for (const QQuickItem* at = item; at != nullptr; at = at->parentItem()) {
        if (window_button_names().contains(at->objectName())) {
            return true;
        }
    }
    return false;
}

// No drawn control of the page (a button, a text field, a search capsule)
// shares any pixel with the window buttons.
inline void buttons_clear_of_controls(QQuickWindow* window, const char* place) {
    const QRectF buttons = window_buttons_rect(window);
    QVERIFY2(!buttons.isEmpty(), place);
    for (QQuickItem* item : visual_items(window->contentItem())) {
        if (!item->isVisible() || drawn_opacity(item) == 0.0 || inside_window_buttons(item)) {
            continue;
        }
        QQuickItem* parent = item->parentItem();
        const bool capsule = parent != nullptr &&
            (parent->objectName() == QLatin1String("searchBar") ||
             parent->objectName() == QLatin1String("librarySearchBar"));
        const bool control =
            item->inherits("QQuickAbstractButton") || item->inherits("QQuickTextInput") || capsule;
        if (control && scene_rect(item).intersects(buttons)) {
            QFAIL(qPrintable(QStringLiteral("%1: %2 under the window buttons")
                                 .arg(QLatin1String(place), item->metaObject()->className())));
        }
    }
}

inline QString accessible_name(QQuickItem* item) {
    QAccessibleInterface* accessible = QAccessible::queryAccessibleInterface(item);
    return accessible != nullptr ? accessible->text(QAccessible::Name) : QString();
}

// Clicks a window button by name, which must be shown.
inline void click_window_button(QQuickWindow* window, const QString& name) {
    QQuickItem* button = window_button(window, name);
    QVERIFY2(button_shown(button), qPrintable(name));
    click_and_wait(window, center_of(button));
}

// The reader and video windows the shell created, shown without a book or a
// video.
inline void show_side_windows(Shell& shell, QQuickWindow*& reader, QQuickWindow*& video) {
    NIRATAN_SETUP(wait_for_window(shell.main, QStringLiteral("readerWindow"), reader));
    NIRATAN_SETUP(show_window(reader));
    NIRATAN_SETUP(wait_for_window(shell.main, QStringLiteral("videoWindow"), video));
    show_window(video);
}

// An open overlay at rest starts at or below the strip and shares no pixel
// with the window buttons, which still show.
inline void overlay_below_strip(QQuickWindow* window, QQuickItem* overlay,
                                const ChromeMetrics& metrics) {
    QVERIFY(overlay != nullptr);
    QTRY_VERIFY(overlay->isVisible());
    QVERIFY(settle(overlay));
    NIRATAN_SETUP(wait_buttons_shown(window));
    QVERIFY2(scene_rect(overlay).top() >= metrics.strip, qPrintable(window->objectName()));
    QVERIFY2(!scene_rect(overlay).intersects(window_buttons_rect(window)),
             qPrintable(window->objectName()));
}

// The stored book opened in the shown reader window, and its page.
inline void open_reader_page(Shell& shell, QQuickWindow*& reader, QQuickItem*& page) {
    NIRATAN_SETUP(open_book(shell.main, reader));
    page = find_type(reader->contentItem(), QLatin1StringView("ReaderPage"));
    QVERIFY(page != nullptr);
}

// The Bookshelf search field, clicked until it has the keyboard focus.
inline void focus_library_search(QQuickWindow* main, QQuickItem*& field) {
    field = item_named(main->contentItem(), QStringLiteral("librarySearchField"));
    QVERIFY(field != nullptr);
    QTest::mouseClick(main, Qt::LeftButton, Qt::NoModifier, center_of(field));
    QTRY_VERIFY(field->hasActiveFocus());
}

// The window's frame as drawn: the surface's radius and layer, the
// hairline, the window's own colour, the colour the window shows (its own
// when opaque, else its surface's) and the shadow helper's decision.
struct FrameState {
    qreal radius = -1;
    bool hairline = false;
    bool layer = false;
    QColor color;
    QColor painted;
    bool shadow = false;
};

// False when one of the frame's items is missing.
inline bool read_frame(QQuickWindow* window, FrameState& state) {
    QQuickItem* surface = item_named(window->contentItem(), QStringLiteral("windowFrame"));
    QQuickItem* hairline = item_named(window->contentItem(), QStringLiteral("windowHairline"));
    QObject* helper = window->findChild<QObject*>(QStringLiteral("windowFrameState"));
    QObject* layer = surface != nullptr ? surface->property("layer").value<QObject*>() : nullptr;
    if (hairline == nullptr || helper == nullptr || layer == nullptr) {
        return false;
    }
    state.radius = surface->property("radius").toReal();
    state.hairline = hairline->isVisible();
    state.layer = layer->property("enabled").toBool();
    state.color = window->color();
    state.painted =
        state.color.alpha() > 0 ? state.color : surface->property("color").value<QColor>();
    state.shadow = helper->property("shadowRequested").toBool();
    return true;
}

inline QColor theme_color(QQmlEngine& engine, const char* name) {
    QObject* theme =
        engine.singletonInstance<QObject*>(QStringLiteral("Niratan"), QStringLiteral("Theme"));
    return theme != nullptr ? theme->property(name).value<QColor>() : QColor();
}

// Framed: rounded to `radius`, the hairline drawn, the window's own colour
// transparent and the shadow asked for.
inline void wait_framed(QQuickWindow* window, qreal radius) {
    FrameState state;
    QTRY_VERIFY2(read_frame(window, state) && state.shadow && state.hairline,
                 qPrintable(window->objectName()));
    QCOMPARE(state.radius, radius);
    // The corner mask layer only where the scene graph can draw it: the
    // software renderer of the offscreen platform cannot.
    QCOMPARE(state.layer, radius > 0 && window->property("canMaskCorners").toBool());
    QCOMPARE(state.color.alpha(), 0);
}

// Square: no radius, layer, hairline or shadow, and the window showing
// `color` as before the frame.
inline void wait_square(QQuickWindow* window, const QColor& color) {
    FrameState state;
    QTRY_VERIFY2(read_frame(window, state) && !state.shadow && !state.hairline,
                 qPrintable(window->objectName()));
    QCOMPARE(state.radius, 0.0);
    QVERIFY(!state.layer);
    QCOMPARE(state.painted, color);
}

// The opacity of the window's content item, which plays the open motion;
// -1 when it is missing.
inline qreal content_opacity(QQuickWindow* window) {
    const QQuickItem* content = item_named(window->contentItem(), QStringLiteral("windowContent"));
    return content != nullptr ? content->opacity() : -1;
}

// The lowest content opacity seen while sampling for `ms` milliseconds,
// several times a frame.
inline qreal lowest_content_opacity(QQuickWindow* window, int ms) {
    qreal lowest = content_opacity(window);
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) {
        QTest::qWait(4);
        lowest = qMin(lowest, content_opacity(window));
    }
    return lowest;
}

}  // namespace niratan::test::chrome
