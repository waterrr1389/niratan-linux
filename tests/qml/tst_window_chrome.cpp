// SPDX-License-Identifier: GPL-3.0-or-later
//
// The frameless main, reader and video windows (ChromeWindow, WindowChrome)
// and their window buttons (WindowButtons).
// Niratan has no counterpart: AppKit draws the Mac title bar, merged into the
// main window's toolbar row (NativeMac/NativeMacRootView.swift) and
// transparent over the reader's and the video's full-size content
// (NativeMac/ReaderWindowPresenter.swift and NativeMac/VideoWindowPresenter.swift
// `makeWindow`). The toolbar row's empty space and the reader's and video's top
// strip move the window and toggle maximised on a double click, a band along
// every edge resizes it, controls and overlays keep their input, full screen
// has none of it, and NIRATAN_SYSTEM_TITLEBAR restores the system frame.
// The minimise, maximise/restore and close buttons reach their window, hide
// with the reader's focus mode and in full screen (Swift
// ReaderWindowChromeController.setFocusModeEnabled,
// VideoWindowChromeController.applyChromeVisibility), cover no toolbar
// control, and push the trailing overlays below the strip. Windowed, the
// frame rounds the main and reader windows' corners, draws the hairline and
// asks KWin for the shadow; maximised, full screen and in the escape hatch
// the window is square. Shown from hidden, the content fades and
// rises in; restoring from minimised or full screen plays nothing.
//
// Every interaction is real input sent to the real windows: MainWindow loaded
// from the module, and the reader and video windows the shell creates. The
// offscreen platform cannot move or resize a window, so the requests are
// observed through ChromeWindow's systemMoveRequested and
// systemResizeRequested. Points are computed from the items found, never
// written as numbers; the strip and band sizes come from the theme.

#include "video_window_fixture.h"
#include "window_chrome_fixture.h"

#include "../support/qml_test_app.h"
#include "../support/quick_items.h"
#include "../support/sync_book.h"
#include "data_root.h"
#include "setup_step.h"

#include <QByteArray>
#include <QColor>
#include <QFile>
#include <QTemporaryDir>
#include <QCursor>
#include <QGuiApplication>
#include <QLatin1StringView>
#include <QList>
#include <QMetaObject>
#include <QObject>
#include <QPoint>
#include <QPointF>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QStyleHints>
#include <QTest>
#include <QVariant>
#include <QWindow>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <memory>
#include <optional>

namespace {

using niratan::test::find_type;
using niratan::test::item_named;
using niratan::test::items_named;
using namespace niratan::test::chrome;

}  // namespace

class WindowChromeTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void frameless_flags_follow_the_switch_data();
    void frameless_flags_follow_the_switch();
    void escape_hatch_keeps_the_system_frame();
    void toolbar_space_moves_the_window();
    void toolbar_controls_keep_their_input();
    void presses_below_the_toolbar_do_not_move();
    void double_click_toggles_maximized();
    void reader_strip_moves_and_maximizes();
    void video_strip_moves_and_maximizes();
    void overlays_keep_the_strip_area();
    void edges_resize_with_their_cursors();
    void maximized_window_has_no_resize_band();
    void full_screen_video_has_no_title_bar();
    void title_bar_press_keeps_keyboard_focus();
    void window_buttons_show_in_every_window();
    void minimize_button_minimizes();
    void maximize_button_toggles_and_renames();
    void maximized_buttons_reach_the_screen_corner();
    void close_button_closes_each_window();
    void escape_hatch_has_no_window_buttons();
    void full_screen_video_hides_window_buttons();
    void reader_focus_mode_hides_window_buttons();
    void window_buttons_clear_the_toolbars();
    void window_button_click_keeps_keyboard_focus();
    void trailing_overlays_start_below_the_strip();
    void windowed_frame_rounds_main_and_reader();
    void maximized_and_full_screen_are_square();
    void escape_hatch_has_no_frame();
    void shadow_follows_the_window_state();
    void content_plays_the_open_motion_only_when_shown();

   private:
    // One data root for the whole run: the view model singletons keep the
    // root they were created with.
    std::unique_ptr<niratan::test::TempDataRoot> root_;
    niratan::test::VideoFixture fixture_;
};

void WindowChromeTest::initTestCase() {
    qunsetenv(kSwitch);
    root_ = std::make_unique<niratan::test::TempDataRoot>();
    QVERIFY(root_->isValid());
    QVERIFY(niratan::test::make_sync_book(kBook, 10, 1000));
    fixture_ = niratan::test::make_video_fixture(root_->path());
}

void WindowChromeTest::frameless_flags_follow_the_switch_data() {
    QTest::addColumn<bool>("set");
    QTest::addColumn<QByteArray>("value");
    QTest::addColumn<bool>("frameless");

    QTest::newRow("unset") << false << QByteArray() << true;
    QTest::newRow("empty") << true << QByteArray("") << true;
    QTest::newRow("zero") << true << QByteArray("0") << true;
    QTest::newRow("one") << true << QByteArray("1") << false;
    QTest::newRow("yes") << true << QByteArray("yes") << false;
}

// The switch decides the three windows' flags.
void WindowChromeTest::frameless_flags_follow_the_switch() {
    QFETCH(bool, set);
    QFETCH(QByteArray, value);
    QFETCH(bool, frameless);

    Shell shell(set ? std::optional<QByteArray>(value) : std::nullopt);
    NIRATAN_SETUP(niratan::test::show_main_window(shell.engine, shell.main));
    QQuickWindow* reader = nullptr;
    NIRATAN_SETUP(wait_for_window(shell.main, QStringLiteral("readerWindow"), reader));
    QQuickWindow* video = nullptr;
    NIRATAN_SETUP(wait_for_window(shell.main, QStringLiteral("videoWindow"), video));

    for (QQuickWindow* window : {shell.main, reader, video}) {
        QCOMPARE(window->flags().testFlag(Qt::FramelessWindowHint), frameless);
        if (!frameless) {
            QCOMPARE(window->flags(), Qt::WindowFlags(Qt::Window));
        }
        QCOMPARE(window->property("customChrome").toBool(), frameless);
    }
}

// With the escape hatch nothing in any window moves or resizes it, and
// the title bar and resize items are there but disabled.
void WindowChromeTest::escape_hatch_keeps_the_system_frame() {
    Shell shell(QByteArray("1"));
    NIRATAN_SETUP(open_shell(shell));
    Requests& requests = *shell.requests;

    NIRATAN_SETUP(drag_toolbar_points(shell, 0));
    NIRATAN_SETUP(no_resize_at_edges(requests, shell.metrics));

    QQuickWindow* reader = nullptr;
    NIRATAN_SETUP(wait_for_window(shell.main, QStringLiteral("readerWindow"), reader));
    NIRATAN_SETUP(show_window(reader));
    QQuickWindow* video = nullptr;
    NIRATAN_SETUP(wait_for_window(shell.main, QStringLiteral("videoWindow"), video));
    NIRATAN_SETUP(show_window(video));
    for (QQuickWindow* window : {reader, video}) {
        Requests strip(window);
        QVERIFY(strip.valid());
        QCOMPARE(strip.moves_after(strip_point(window, shell.metrics), QPoint(1, 0)), 0);
    }

    for (QQuickWindow* window : {shell.main, reader, video}) {
        const QList<QQuickItem*> bars =
            items_named(window->contentItem(), QStringLiteral("windowTitleBar"));
        const QList<QQuickItem*> bands =
            items_named(window->contentItem(), QStringLiteral("windowResizeEdge"));
        QVERIFY2(!bars.isEmpty(), qPrintable(window->objectName()));
        QVERIFY2(!bands.isEmpty(), qPrintable(window->objectName()));
        for (QQuickItem* item : bars + bands) {
            QVERIFY2(!item->isEnabled(), qPrintable(window->objectName()));
        }
    }
}

// A drag on each place of empty toolbar-row space moves the window once.
void WindowChromeTest::toolbar_space_moves_the_window() {
    Shell shell;
    NIRATAN_SETUP(open_shell(shell));
    Requests& requests = *shell.requests;

    NIRATAN_SETUP(drag_toolbar_points(shell, 1));
    QCOMPARE(requests.resizes.count(), 0);
}

// A drag on a toolbar control moves nothing, and the control still works.
void WindowChromeTest::toolbar_controls_keep_their_input() {
    Shell shell;
    NIRATAN_SETUP(open_shell(shell));
    show_section(shell.main, 1);
    Requests& requests = *shell.requests;
    QQuickItem* content = shell.main->contentItem();

    QQuickItem* field = nullptr;
    QTRY_VERIFY((field = item_named(content, QStringLiteral("librarySearchField"))) != nullptr);
    QVERIFY(settle(field));
    QCOMPARE(requests.moves_after(center_of(field), QPoint(1, 0)), 0);
    QTest::mouseClick(shell.main, Qt::LeftButton, Qt::NoModifier, center_of(field));
    QTRY_VERIFY(field->hasActiveFocus());

    QQuickItem* select = item_named(content, QStringLiteral("selectBooksButton"));
    QQuickItem* library = find_type(content, QLatin1StringView("LibraryPage"));
    QVERIFY(select != nullptr);
    QVERIFY(library != nullptr);
    QCOMPARE(requests.moves_after(center_of(select), QPoint(0, 1)), 0);
    QTest::mouseClick(shell.main, Qt::LeftButton, Qt::NoModifier, center_of(select));
    QTRY_VERIFY(library->property("selecting").toBool());

    QQuickItem* toggle = visible_with_symbol(content, QStringLiteral("sidebar.leading"));
    QVERIFY(toggle != nullptr);
    QCOMPARE(requests.moves_after(center_of(toggle), QPoint(0, 1)), 0);
    QVERIFY(shell.main->property("sidebarVisible").toBool());
    QTest::mouseClick(shell.main, Qt::LeftButton, Qt::NoModifier, center_of(toggle));
    QTRY_VERIFY(!shell.main->property("sidebarVisible").toBool());
}

// A drag below the toolbar row moves nothing.
void WindowChromeTest::presses_below_the_toolbar_do_not_move() {
    Shell shell;
    NIRATAN_SETUP(open_shell(shell));
    show_section(shell.main, 1);
    Requests& requests = *shell.requests;
    QQuickItem* content = shell.main->contentItem();

    QQuickItem* grid = nullptr;
    QTRY_VERIFY((grid = item_named(content, QStringLiteral("libraryBookGrid"))) != nullptr);
    QVERIFY(settle(grid));
    const QPoint gridCorner =
        scene_point(grid, QPointF(grid->width(), grid->height())) - QPoint(40, 40);
    QCOMPARE(requests.moves_after(gridCorner, QPoint(-1, -1)), 0);

    QQuickItem* toggle = visible_with_symbol(content, QStringLiteral("sidebar.leading"));
    QVERIFY(toggle != nullptr);
    const QPoint sidebarEmpty(scene_point(toggle, QPointF(0, 0)).x() / 2,
                              shell.main->height() - 60);
    QCOMPARE(requests.moves_after(sidebarEmpty, QPoint(1, 0)), 0);
}

// A double click on empty toolbar space toggles maximised; one on a
// toolbar control does not.
void WindowChromeTest::double_click_toggles_maximized() {
    Shell shell;
    NIRATAN_SETUP(open_shell(shell));
    QCOMPARE(shell.main->visibility(), QWindow::Windowed);

    QPoint gap;
    NIRATAN_SETUP(bookshelf_gap(shell.main, shell.metrics, gap));
    QTest::mouseDClick(shell.main, Qt::LeftButton, Qt::NoModifier, gap);
    NIRATAN_SETUP(wait_for_visibility(shell.main, QWindow::Maximized));

    NIRATAN_SETUP(bookshelf_gap(shell.main, shell.metrics, gap));
    QTest::mouseDClick(shell.main, Qt::LeftButton, Qt::NoModifier, gap);
    NIRATAN_SETUP(wait_for_visibility(shell.main, QWindow::Windowed));

    QQuickItem* field = item_named(shell.main->contentItem(), QStringLiteral("librarySearchField"));
    QVERIFY(field != nullptr);
    QVERIFY(settle(field));
    QTest::mouseDClick(shell.main, Qt::LeftButton, Qt::NoModifier, center_of(field));
    QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval());
    QCOMPARE(shell.main->visibility(), QWindow::Windowed);
}

// The reader's top strip moves the window and toggles maximised; a press
// below it reaches the page.
void WindowChromeTest::reader_strip_moves_and_maximizes() {
    Shell shell;
    NIRATAN_SETUP(open_shell(shell));
    QQuickWindow* reader = nullptr;
    NIRATAN_SETUP(open_book(shell.main, reader));
    Requests requests(reader);
    QVERIFY(requests.valid());
    const QPoint strip = strip_point(reader, shell.metrics);

    QCOMPARE(requests.moves_after(strip, QPoint(1, 0)), 1);
    QCOMPARE(requests.moves_after(below_strip(reader, shell.metrics), QPoint(1, 0)), 0);

    QCOMPARE(reader->visibility(), QWindow::Windowed);
    QTest::mouseDClick(reader, Qt::LeftButton, Qt::NoModifier, strip);
    NIRATAN_SETUP(wait_for_visibility(reader, QWindow::Maximized));
    QTest::mouseDClick(reader, Qt::LeftButton, Qt::NoModifier, strip_point(reader, shell.metrics));
    NIRATAN_SETUP(wait_for_visibility(reader, QWindow::Windowed));
}

// The video window's top strip moves it over the empty and the loaded
// stage, and a double click there toggles maximised, never full screen.
void WindowChromeTest::video_strip_moves_and_maximizes() {
    Shell shell;
    NIRATAN_SETUP(open_shell(shell));
    QQuickWindow* video = nullptr;
    NIRATAN_SETUP(wait_for_window(shell.main, QStringLiteral("videoWindow"), video));
    NIRATAN_SETUP(show_window(video));
    Requests requests(video);
    QVERIFY(requests.valid());
    QCOMPARE(requests.moves_after(strip_point(video, shell.metrics), QPoint(1, 0)), 1);
    QCOMPARE(requests.moves_after(below_strip(video, shell.metrics), QPoint(1, 0)), 0);
    QVERIFY(QMetaObject::invokeMethod(video, "close"));
    QTRY_VERIFY(!video->isVisible());

    QVERIFY(niratan::test::open_clip(shell.main, fixture_.alpha) == video);
    QQuickItem* player = nullptr;
    NIRATAN_SETUP(niratan::test::wait_for_player(video, player));
    QVERIFY(settle(player));
    QCOMPARE(requests.moves_after(strip_point(video, shell.metrics), QPoint(1, 0)), 1);
    QCOMPARE(requests.moves_after(below_strip(video, shell.metrics), QPoint(1, 0)), 0);

    QCOMPARE(video->visibility(), QWindow::Windowed);
    QTest::mouseDClick(video, Qt::LeftButton, Qt::NoModifier, strip_point(video, shell.metrics));
    NIRATAN_SETUP(wait_for_visibility(video, QWindow::Maximized));
    QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval());
    QCOMPARE(video->visibility(), QWindow::Maximized);
    QTest::mouseDClick(video, Qt::LeftButton, Qt::NoModifier, strip_point(video, shell.metrics));
    NIRATAN_SETUP(wait_for_visibility(video, QWindow::Windowed));
}

// An overlay over the strip keeps its input: the reader's Go To panel.
void WindowChromeTest::overlays_keep_the_strip_area() {
    Shell shell;
    NIRATAN_SETUP(open_shell(shell));
    const int strip = shell.metrics.strip;

    QQuickWindow* reader = nullptr;
    NIRATAN_SETUP(open_book(shell.main, reader));
    Requests readerRequests(reader);
    QVERIFY(readerRequests.valid());
    QQuickItem* page = find_type(reader->contentItem(), QLatin1StringView("ReaderPage"));
    QVERIFY(page != nullptr);
    QVERIFY(QMetaObject::invokeMethod(page, "openTool", Q_ARG(QVariant, QStringLiteral("goTo"))));
    QQuickItem* panel = item_named(reader->contentItem(), QStringLiteral("readerLeadingPanel"));
    QVERIFY(panel != nullptr);
    QTRY_VERIFY(panel->isVisible());
    QVERIFY(settle(panel));
    const int panelTop = scene_point(panel, QPointF(0, 0)).y();
    QVERIFY(panelTop < strip);
    const QPoint inPanel(center_of(panel).x(), (panelTop + strip) / 2);
    QCOMPARE(readerRequests.moves_after(inPanel, QPoint(1, 0)), 0);
    click_and_wait(reader, inPanel);
    QCOMPARE(page->property("activeTool").toString(), QStringLiteral("goTo"));
    QCOMPARE(readerRequests.moves.count(), 0);
}

// Every edge and corner of the windowed main window resizes it from the
// matching edges, with the matching cursor.
void WindowChromeTest::edges_resize_with_their_cursors() {
    Shell shell;
    QPoint gap;
    NIRATAN_SETUP(open_shell_at_gap(shell, gap));
    Requests& requests = *shell.requests;

    for (const EdgePlace& place : edge_places()) {
        const QPoint point = edge_point(shell.main, shell.metrics, place);
        QTest::mouseMove(shell.main, point);
        QTRY_VERIFY2(shell.main->cursor().shape() == place.cursor, place.name);

        QVERIFY2(requests.resizes_after(point, inward(place)) == 1, place.name);
        QVERIFY2(requests.resizes.constLast().constFirst().toInt() == place.edges, place.name);
    }
    QCOMPARE(requests.moves.count(), 0);
}

// A maximised window has no resize band; its toolbar still moves it.
void WindowChromeTest::maximized_window_has_no_resize_band() {
    Shell shell;
    NIRATAN_SETUP(open_shell(shell));
    Requests& requests = *shell.requests;

    shell.main->showMaximized();
    NIRATAN_SETUP(wait_for_visibility(shell.main, QWindow::Maximized));
    QPoint gap;
    NIRATAN_SETUP(bookshelf_gap(shell.main, shell.metrics, gap));
    NIRATAN_SETUP(no_resize_at_edges(requests, shell.metrics));
    QCOMPARE(requests.moves_after(gap, QPoint(1, 0)), 1);
}

// Full screen video has no strip and no resize band; both return when
// it leaves full screen.
void WindowChromeTest::full_screen_video_has_no_title_bar() {
    Shell shell;
    NIRATAN_SETUP(open_shell(shell));
    QQuickWindow* video = nullptr;
    QQuickItem* player = nullptr;
    NIRATAN_SETUP(open_video(shell, fixture_.alpha, video, player));
    Requests requests(video);
    QVERIFY(requests.valid());

    QVERIFY(QMetaObject::invokeMethod(player, "toggleFullScreen"));
    NIRATAN_SETUP(wait_for_visibility(video, QWindow::FullScreen));
    QVERIFY(settle(player));
    QCOMPARE(requests.moves_after(strip_point(video, shell.metrics), QPoint(1, 0)), 0);
    NIRATAN_SETUP(no_resize_at_edges(requests, shell.metrics));
    QCOMPARE(requests.moves.count(), 0);

    QVERIFY(QMetaObject::invokeMethod(player, "toggleFullScreen"));
    NIRATAN_SETUP(wait_for_visibility(video, QWindow::Windowed));
    QVERIFY(settle(player));
    QCOMPARE(requests.moves_after(strip_point(video, shell.metrics), QPoint(1, 0)), 1);
    const EdgePlace& left = edge_places().constFirst();
    QCOMPARE(requests.resizes_after(edge_point(video, shell.metrics, left), inward(left)), 1);
    QCOMPARE(requests.resizes.constLast().constFirst().toInt(), left.edges);
}

// A click on the title bar leaves the keyboard focus where it was.
void WindowChromeTest::title_bar_press_keeps_keyboard_focus() {
    Shell shell;
    QPoint gap;
    NIRATAN_SETUP(open_shell_at_gap(shell, gap));
    Requests& requests = *shell.requests;

    QQuickItem* field = item_named(shell.main->contentItem(), QStringLiteral("librarySearchField"));
    QVERIFY(field != nullptr);
    QTest::mouseClick(shell.main, Qt::LeftButton, Qt::NoModifier, center_of(field));
    QTRY_VERIFY(field->hasActiveFocus());
    QQuickItem* focused = shell.main->activeFocusItem();

    click_and_wait(shell.main, gap);
    QCOMPARE(shell.main->activeFocusItem(), focused);
    QVERIFY(field->hasActiveFocus());

    // The same press dragged is a title-bar press: the window moves and the
    // focus still stays.
    QCOMPARE(requests.moves_after(gap, QPoint(1, 0)), 1);
    QCOMPARE(shell.main->activeFocusItem(), focused);
}

// The main, reader and video windows each show the three buttons.
void WindowChromeTest::window_buttons_show_in_every_window() {
    Shell shell;
    NIRATAN_SETUP(open_shell(shell));
    QQuickWindow* reader = nullptr;
    QQuickWindow* video = nullptr;
    NIRATAN_SETUP(show_side_windows(shell, reader, video));

    for (QQuickWindow* window : {shell.main, reader, video}) {
        NIRATAN_SETUP(wait_buttons_shown(window));
    }
}

// Minimise minimises the window.
void WindowChromeTest::minimize_button_minimizes() {
    Shell shell;
    NIRATAN_SETUP(open_shell(shell));
    NIRATAN_SETUP(wait_buttons_shown(shell.main));

    NIRATAN_SETUP(click_window_button(shell.main, QStringLiteral("windowMinimizeButton")));
    NIRATAN_SETUP(wait_for_visibility(shell.main, QWindow::Minimized));
}

// Maximise maximises and becomes Restore; restore returns to windowed.
void WindowChromeTest::maximize_button_toggles_and_renames() {
    Shell shell;
    NIRATAN_SETUP(open_shell(shell));
    NIRATAN_SETUP(wait_buttons_shown(shell.main));
    const QString name = QStringLiteral("windowMaximizeButton");
    QCOMPARE(accessible_name(window_button(shell.main, name)), QStringLiteral("Maximize"));

    NIRATAN_SETUP(click_window_button(shell.main, name));
    NIRATAN_SETUP(wait_for_visibility(shell.main, QWindow::Maximized));
    NIRATAN_SETUP(wait_buttons_shown(shell.main));
    QTRY_COMPARE(accessible_name(window_button(shell.main, name)), QStringLiteral("Restore"));

    NIRATAN_SETUP(click_window_button(shell.main, name));
    NIRATAN_SETUP(wait_for_visibility(shell.main, QWindow::Windowed));
    QTRY_COMPARE(accessible_name(window_button(shell.main, name)), QStringLiteral("Maximize"));
}

// Maximised, the buttons reach the screen's top and trailing edges: a press
// in the top edge above maximise restores, one in the top trailing corner
// closes.
void WindowChromeTest::maximized_buttons_reach_the_screen_corner() {
    Shell shell;
    NIRATAN_SETUP(open_shell(shell));
    NIRATAN_SETUP(wait_buttons_shown(shell.main));
    shell.main->showMaximized();
    NIRATAN_SETUP(wait_for_visibility(shell.main, QWindow::Maximized));
    NIRATAN_SETUP(wait_buttons_shown(shell.main));

    QQuickItem* maximize = window_button(shell.main, QStringLiteral("windowMaximizeButton"));
    QVERIFY(maximize != nullptr);
    QTRY_VERIFY(scene_rect(maximize).top() > 0 &&
                scene_rect(maximize).right() > shell.main->width() / 2);
    NIRATAN_SETUP(click_and_wait(shell.main, QPoint(center_of(maximize).x(), 0)));
    NIRATAN_SETUP(wait_for_visibility(shell.main, QWindow::Windowed));

    shell.main->showMaximized();
    NIRATAN_SETUP(wait_for_visibility(shell.main, QWindow::Maximized));
    NIRATAN_SETUP(wait_buttons_shown(shell.main));
    QQuickItem* close = window_button(shell.main, QStringLiteral("windowCloseButton"));
    QQuickItem* reach =
        item_named(shell.main->contentItem(), QStringLiteral("windowButtonsEdgeReach"));
    QVERIFY(close != nullptr && reach != nullptr);
    // Laid out for the maximised width: close short of the trailing edge,
    // its reach up to it.
    QTRY_VERIFY(scene_rect(close).right() < shell.main->width() - 1 &&
                scene_rect(reach).right() >= shell.main->width());
    QSignalSpy closing(shell.main, SIGNAL(closing(QQuickCloseEvent*)));
    QVERIFY(closing.isValid());
    NIRATAN_SETUP(click_and_wait(shell.main, QPoint(shell.main->width() - 1, 0)));
    QTRY_VERIFY(!shell.main->isVisible());
    QCOMPARE(closing.count(), 1);
}

// Close runs each window's close, as Alt+F4 does.
void WindowChromeTest::close_button_closes_each_window() {
    Shell shell;
    NIRATAN_SETUP(open_shell(shell));
    QQuickWindow* reader = nullptr;
    NIRATAN_SETUP(open_book(shell.main, reader));
    QQuickWindow* video = nullptr;
    NIRATAN_SETUP(wait_for_window(shell.main, QStringLiteral("videoWindow"), video));
    NIRATAN_SETUP(show_window(video));
    QSignalSpy videoClosed(video, SIGNAL(videoClosed()));
    QVERIFY(videoClosed.isValid());

    for (QQuickWindow* window : {reader, video, shell.main}) {
        QSignalSpy closing(window, SIGNAL(closing(QQuickCloseEvent*)));
        QVERIFY(closing.isValid());
        NIRATAN_SETUP(wait_buttons_shown(window));
        NIRATAN_SETUP(click_window_button(window, QStringLiteral("windowCloseButton")));
        QTRY_VERIFY2(!window->isVisible(), qPrintable(window->objectName()));
        QCOMPARE(closing.count(), 1);
    }
    QCOMPARE(videoClosed.count(), 1);
}

// The escape hatch shows no window button and leaves the toolbars'
// trailing room as it is.
void WindowChromeTest::escape_hatch_has_no_window_buttons() {
    Shell shell(QByteArray("1"));
    NIRATAN_SETUP(open_shell(shell));
    QQuickWindow* reader = nullptr;
    QQuickWindow* video = nullptr;
    NIRATAN_SETUP(show_side_windows(shell, reader, video));

    QVERIFY(shell.main->property("toolbarTrailingInset").isValid());
    QCOMPARE(shell.main->property("toolbarTrailingInset").toReal(), 0.0);
    for (QQuickWindow* window : {shell.main, reader, video}) {
        NIRATAN_SETUP(wait_buttons_hidden(window));
    }
}

// Full screen video has no window button; windowed again shows them.
void WindowChromeTest::full_screen_video_hides_window_buttons() {
    Shell shell;
    NIRATAN_SETUP(open_shell(shell));
    QQuickWindow* video = nullptr;
    QQuickItem* player = nullptr;
    NIRATAN_SETUP(open_video(shell, fixture_.alpha, video, player));
    player->setProperty("chromeVisible", true);
    NIRATAN_SETUP(wait_buttons_shown(video));

    QVERIFY(QMetaObject::invokeMethod(player, "toggleFullScreen"));
    NIRATAN_SETUP(wait_for_visibility(video, QWindow::FullScreen));
    NIRATAN_SETUP(wait_buttons_hidden(video));

    QVERIFY(QMetaObject::invokeMethod(player, "toggleFullScreen"));
    NIRATAN_SETUP(wait_for_visibility(video, QWindow::Windowed));
    player->setProperty("chromeVisible", true);
    NIRATAN_SETUP(wait_buttons_shown(video));
}

// The reader's focus mode hides the buttons, and their place takes no
// click; leaving it shows them again.
void WindowChromeTest::reader_focus_mode_hides_window_buttons() {
    Shell shell;
    NIRATAN_SETUP(open_shell(shell));
    QQuickWindow* reader = nullptr;
    QQuickItem* page = nullptr;
    NIRATAN_SETUP(open_reader_page(shell, reader, page));
    NIRATAN_SETUP(wait_buttons_shown(reader));
    const QPoint closePlace = center_of(window_button(reader, QStringLiteral("windowCloseButton")));
    QSignalSpy closing(reader, SIGNAL(closing(QQuickCloseEvent*)));
    QVERIFY(closing.isValid());

    page->setProperty("focusMode", true);
    NIRATAN_SETUP(wait_buttons_hidden(reader));
    click_and_wait(reader, closePlace);
    QCOMPARE(closing.count(), 0);
    QVERIFY(reader->isVisible());

    page->setProperty("focusMode", false);
    NIRATAN_SETUP(wait_buttons_shown(reader));
}

// In each section and on Statistics the buttons cover no toolbar control.
void WindowChromeTest::window_buttons_clear_the_toolbars() {
    Shell shell;
    NIRATAN_SETUP(open_shell(shell));
    NIRATAN_SETUP(wait_buttons_shown(shell.main));

    NIRATAN_SETUP(visit_toolbar_points(shell.main, shell.metrics, [&](const char* place, QPoint) {
        buttons_clear_of_controls(shell.main, place);
    }));
}

// A click on a window button leaves the keyboard focus where it was.
void WindowChromeTest::window_button_click_keeps_keyboard_focus() {
    Shell shell;
    NIRATAN_SETUP(open_shell(shell));
    show_section(shell.main, 1);
    NIRATAN_SETUP(wait_buttons_shown(shell.main));
    QQuickItem* field = nullptr;
    NIRATAN_SETUP(focus_library_search(shell.main, field));
    QQuickItem* focused = shell.main->activeFocusItem();

    const QString name = QStringLiteral("windowMaximizeButton");
    NIRATAN_SETUP(click_window_button(shell.main, name));
    NIRATAN_SETUP(wait_for_visibility(shell.main, QWindow::Maximized));
    QCOMPARE(shell.main->activeFocusItem(), focused);
    NIRATAN_SETUP(wait_buttons_shown(shell.main));
    NIRATAN_SETUP(click_window_button(shell.main, name));
    NIRATAN_SETUP(wait_for_visibility(shell.main, QWindow::Windowed));
    QCOMPARE(shell.main->activeFocusItem(), focused);
    QVERIFY(field->hasActiveFocus());
}

// The reader's Appearance panel and the video Inspector start below the
// strip and clear of the window buttons.
void WindowChromeTest::trailing_overlays_start_below_the_strip() {
    Shell shell;
    NIRATAN_SETUP(open_shell(shell));

    QQuickWindow* reader = nullptr;
    QQuickItem* page = nullptr;
    NIRATAN_SETUP(open_reader_page(shell, reader, page));
    QVERIFY(
        QMetaObject::invokeMethod(page, "openTool", Q_ARG(QVariant, QStringLiteral("appearance"))));
    QQuickItem* panel = item_named(reader->contentItem(), QStringLiteral("readerTrailingPanel"));
    NIRATAN_SETUP(overlay_below_strip(reader, panel, shell.metrics));

    QQuickWindow* video = nullptr;
    QQuickItem* player = nullptr;
    NIRATAN_SETUP(open_video(shell, fixture_.alpha, video, player));
    player->setProperty("inspectorOpen", true);
    QQuickItem* inspector = item_named(video->contentItem(), QStringLiteral("videoInspectorPanel"));
    NIRATAN_SETUP(overlay_below_strip(video, inspector, shell.metrics));
}

// Windowed, the main and reader windows are rounded to the theme's
// window radius with the hairline and a transparent window colour; the video
// window keeps square corners with the hairline.
void WindowChromeTest::windowed_frame_rounds_main_and_reader() {
    Shell shell;
    NIRATAN_SETUP(open_shell(shell));
    const int radius = theme_int(shell.engine, "windowRadius");
    QVERIFY2(radius > 0, "Theme.windowRadius is missing");
    QQuickWindow* reader = nullptr;
    QQuickItem* page = nullptr;
    NIRATAN_SETUP(open_reader_page(shell, reader, page));
    QQuickWindow* video = nullptr;
    QQuickItem* player = nullptr;
    NIRATAN_SETUP(open_video(shell, fixture_.alpha, video, player));
    NIRATAN_SETUP(wait_for_visibility(video, QWindow::Windowed));

    NIRATAN_SETUP(wait_framed(shell.main, radius));
    NIRATAN_SETUP(wait_framed(reader, radius));
    NIRATAN_SETUP(wait_framed(video, 0));
}

// Maximised and full screen, the window is square without the hairline
// or the layer, showing its colour as before. The window itself stays
// transparent: KWin kept black corners on a window that turned opaque while
// maximised once it was restored and rounded again.
void WindowChromeTest::maximized_and_full_screen_are_square() {
    Shell shell;
    NIRATAN_SETUP(open_shell(shell));
    shell.main->showMaximized();
    NIRATAN_SETUP(wait_for_visibility(shell.main, QWindow::Maximized));
    NIRATAN_SETUP(wait_square(shell.main, theme_color(shell.engine, "windowBackground")));
    QCOMPARE(shell.main->color().alpha(), 0);

    QQuickWindow* video = nullptr;
    QQuickItem* player = nullptr;
    NIRATAN_SETUP(open_video(shell, fixture_.alpha, video, player));
    QVERIFY(QMetaObject::invokeMethod(player, "toggleFullScreen"));
    NIRATAN_SETUP(wait_for_visibility(video, QWindow::FullScreen));
    NIRATAN_SETUP(wait_square(video, theme_color(shell.engine, "videoBackground")));
    QCOMPARE(video->color().alpha(), 0);
}

// With the escape hatch no window has a frame or asks for a shadow.
void WindowChromeTest::escape_hatch_has_no_frame() {
    Shell shell(QByteArray("1"));
    NIRATAN_SETUP(open_shell(shell));
    QQuickWindow* reader = nullptr;
    QQuickWindow* video = nullptr;
    NIRATAN_SETUP(show_side_windows(shell, reader, video));

    const QColor surface = theme_color(shell.engine, "windowBackground");
    NIRATAN_SETUP(wait_square(shell.main, surface));
    NIRATAN_SETUP(wait_square(reader, surface));
    NIRATAN_SETUP(wait_square(video, theme_color(shell.engine, "videoBackground")));
}

// The shadow is asked for exactly while the window is frameless,
// windowed and not tiled; maximising drops it and restoring brings it back.
void WindowChromeTest::shadow_follows_the_window_state() {
    Shell shell;
    NIRATAN_SETUP(open_shell(shell));
    QObject* frame = shell.main->findChild<QObject*>(QStringLiteral("windowFrameState"));
    QVERIFY(frame != nullptr);
    QVERIFY(!frame->property("tiled").toBool());
    QTRY_VERIFY(frame->property("shadowRequested").toBool());

    shell.main->showMaximized();
    NIRATAN_SETUP(wait_for_visibility(shell.main, QWindow::Maximized));
    QTRY_VERIFY(!frame->property("shadowRequested").toBool());

    shell.main->showNormal();
    NIRATAN_SETUP(wait_for_visibility(shell.main, QWindow::Windowed));
    QTRY_VERIFY(frame->property("shadowRequested").toBool());
}

// The window shown from hidden fades its content in; a restore from
// minimised and a return from full screen leave it at full opacity on every
// frame.
void WindowChromeTest::content_plays_the_open_motion_only_when_shown() {
    Shell shell;
    NIRATAN_SETUP(open_shell(shell));
    const int slow = theme_int(shell.engine, "motionSlow");
    QVERIFY(slow > 0);
    QQuickWindow* reader = nullptr;
    NIRATAN_SETUP(wait_for_window(shell.main, QStringLiteral("readerWindow"), reader));
    QVERIFY(!reader->isVisible());

    reader->show();
    QVERIFY(content_opacity(reader) >= 0);
    QVERIFY(lowest_content_opacity(reader, slow / 2) < 1.0);
    QTRY_COMPARE(content_opacity(reader), 1.0);

    reader->showMinimized();
    NIRATAN_SETUP(wait_for_visibility(reader, QWindow::Minimized));
    reader->showNormal();
    NIRATAN_SETUP(wait_for_visibility(reader, QWindow::Windowed));
    QCOMPARE(lowest_content_opacity(reader, slow), 1.0);

    QQuickWindow* video = nullptr;
    QQuickItem* player = nullptr;
    NIRATAN_SETUP(open_video(shell, fixture_.alpha, video, player));
    QTRY_COMPARE(content_opacity(video), 1.0);
    QVERIFY(QMetaObject::invokeMethod(player, "toggleFullScreen"));
    NIRATAN_SETUP(wait_for_visibility(video, QWindow::FullScreen));
    QCOMPARE(lowest_content_opacity(video, slow), 1.0);
    QVERIFY(QMetaObject::invokeMethod(player, "toggleFullScreen"));
    NIRATAN_SETUP(wait_for_visibility(video, QWindow::Windowed));
    QCOMPARE(lowest_content_opacity(video, slow), 1.0);
}

int main(int argc, char* argv[]) {
    // A maximised window takes its screen: the offscreen platform gets one
    // screen wider than the main window's minimum, as a desktop has, instead
    // of its default 800x600.
    QTemporaryDir config_dir;
    if (!config_dir.isValid()) {
        return 1;
    }
    const QString config_path = config_dir.filePath(QStringLiteral("screen.json"));
    QFile config(config_path);
    if (!config.open(QIODevice::WriteOnly)) {
        return 1;
    }
    config.write(R"({"screens": [{"name": "Screen-1", "x": 0, "y": 0, "width": 1280,
        "height": 800, "logicalDpi": 96, "logicalBaseDpi": 96, "dpr": 1}]})");
    config.close();
    qputenv("QT_QPA_PLATFORM", "offscreen:configfile=" + config_path.toUtf8());
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    niratan::test::configure_qml_test_app();
    QGuiApplication::setQuitOnLastWindowClosed(false);

    WindowChromeTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_window_chrome.moc"
