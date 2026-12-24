// SPDX-License-Identifier: GPL-3.0-or-later
//
// The main and the Video window on a desktop with two screens. The main window
// opens as large as it was when it last closed, if the screen has the room. A Video window closed
// while maximized comes back maximized, also after a restart, through
// settings.json's videoWindowMaximized, on the main window's screen.
//
// main() gives Qt's offscreen platform two side-by-side screens of different
// sizes, a laptop panel and a smaller second display, so a frame computed
// against the whole virtual desktop lands across or beyond a screen edge.

#include "video_window_fixture.h"

#include "services/player/video_settings.h"
#include "services/settings/global_settings.h"
#include "services/storage/app_roots.h"
#include "../support/qml_test_app.h"

#include <QByteArray>
#include <QFile>
#include <QGuiApplication>
#include <QMetaObject>
#include <QObject>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QScreen>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>
#include <QVariant>

#include <clocale>

namespace {

// The offscreen platform does not keep the configured order, so screens are
// found by name.
QScreen* screen_named(const QString& name) {
    for (QScreen* screen : QGuiApplication::screens()) {
        if (screen->name() == name) {
            return screen;
        }
    }
    return nullptr;
}

// The frame, title bar included, as the user sees it on the desktop.
QString describe(const QWindow* window) {
    const QRect frame = window->frameGeometry();
    return QStringLiteral("%1,%2 %3x%4")
        .arg(frame.x())
        .arg(frame.y())
        .arg(frame.width())
        .arg(frame.height());
}

}  // namespace

class VideoWindowScreensTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void maximized_state_survives_a_restart_on_its_screen();
    void the_main_window_opens_as_large_as_it_closed();
};

void VideoWindowScreensTest::initTestCase() {
    QCOMPARE(QGuiApplication::screens().size(), 2);
    QVERIFY(screen_named(QStringLiteral("eDP-2")) != nullptr);
    QVERIFY(screen_named(QStringLiteral("Virtual-1")) != nullptr);
    QCOMPARE(screen_named(QStringLiteral("eDP-2"))->geometry(), QRect(0, 0, 1506, 941));
    QCOMPARE(screen_named(QStringLiteral("Virtual-1"))->geometry(), QRect(1506, 0, 1456, 786));
}

namespace {

// Loads MainWindow on the given screen and opens a clip in the Video window.
QQuickWindow* open_video_on(QQmlApplicationEngine& engine, QScreen* screen, const QString& clip) {
    auto* window = niratan::test::load_main_window(engine);
    if (window == nullptr) {
        return nullptr;
    }
    window->setScreen(screen);
    window->setPosition(screen->geometry().topLeft() + QPoint(40, 40));
    if (!QTest::qWaitForWindowExposed(window) ||
        !QTest::qWaitFor([&] { return window->screen() == screen; })) {
        return nullptr;
    }
    auto* video = niratan::test::open_clip(window, clip);
    if (video == nullptr || !QTest::qWaitForWindowExposed(video)) {
        return nullptr;
    }
    return video;
}

bool stored_maximized() {
    return niratan::player::load_video_settings(niratan::storage::data_root())
        .value(QStringLiteral("videoWindowMaximized"))
        .toBool();
}

}  // namespace

// Closing a maximized Video window stores the
// state; a fresh engine, as after restarting Niratan, opens it maximized on
// the main window's screen, and leaving that state fits the frame to the same
// screen. Closing it as a normal window stores that too.
void VideoWindowScreensTest::maximized_state_survives_a_restart_on_its_screen() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const auto fixture = niratan::test::make_video_fixture(root.path());
    QScreen* first = screen_named(QStringLiteral("eDP-2"));
    QScreen* second = screen_named(QStringLiteral("Virtual-1"));
    QVERIFY(first != nullptr && second != nullptr);
    QVERIFY(!stored_maximized());

    {
        QQmlApplicationEngine engine;
        auto* video = open_video_on(engine, first, fixture.alpha);
        QVERIFY(video != nullptr);
        QTRY_COMPARE(video->visibility(), QWindow::Windowed);
        video->showMaximized();
        QTRY_COMPARE(video->visibility(), QWindow::Maximized);
        QTRY_VERIFY(stored_maximized());
        QTRY_VERIFY(video->windowStates() & Qt::WindowMaximized);
        QVERIFY(QMetaObject::invokeMethod(video, "close"));
        QTRY_VERIFY(!video->isVisible());
        QTRY_VERIFY(stored_maximized());
    }

    QQmlApplicationEngine engine;
    auto* video = open_video_on(engine, second, fixture.beta);
    QVERIFY(video != nullptr);
    QTRY_COMPARE(video->visibility(), QWindow::Maximized);
    QTRY_COMPARE(video->screen(), second);
    const QRect available = second->availableGeometry();
    QTRY_VERIFY2(available.contains(video->frameGeometry()),
                 qPrintable(QStringLiteral("maximized frame %1 is not on the main window's screen")
                                .arg(describe(video))));

    video->showNormal();
    QTRY_COMPARE(video->visibility(), QWindow::Windowed);
    QTRY_VERIFY2(
        available.contains(video->frameGeometry()),
        qPrintable(QStringLiteral("restored frame %1 leaves its screen").arg(describe(video))));
    QTRY_COMPARE(video->size(), QSize(1132, 637));
    QVERIFY(QMetaObject::invokeMethod(video, "close"));
    QTRY_VERIFY(!video->isVisible());
    QTRY_VERIFY(!stored_maximized());
}

// Each engine stands for a start of the application. The size stored is the
// normal one, whatever the window was when it closed.
void VideoWindowScreensTest::the_main_window_opens_as_large_as_it_closed() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const QSize standard(960, 640);
    const QSize chosen(1100, 700);
    {
        QQmlApplicationEngine engine;
        auto* window = niratan::test::load_main_window(engine);
        QVERIFY(window != nullptr && QTest::qWaitForWindowExposed(window));
        QCOMPARE(window->size(), standard);
        window->resize(chosen);
        QTRY_COMPARE(window->contentItem()->size().toSize(), chosen);
        window->close();
    }
    {
        QQmlApplicationEngine engine;
        auto* window = niratan::test::load_main_window(engine);
        QVERIFY(window != nullptr && QTest::qWaitForWindowExposed(window));
        QCOMPARE(window->size(), chosen);
        QCOMPARE(window->visibility(), QWindow::Windowed);
        window->showMaximized();
        QTRY_COMPARE(window->visibility(), QWindow::Maximized);
        QTRY_VERIFY(window->contentItem()->width() > chosen.width());
        window->close();
    }
    {
        QQmlApplicationEngine engine;
        auto* window = niratan::test::load_main_window(engine);
        QVERIFY(window != nullptr && QTest::qWaitForWindowExposed(window));
        QCOMPARE(window->visibility(), QWindow::Maximized);
        window->close();
    }
    // A screen that has since become smaller.
    niratan::settings::GlobalSettings settings = niratan::settings::GlobalSettings::at_data_root();
    QCOMPARE(settings.main_window(), (niratan::settings::MainWindowState{1100, 700, true}));
    QCOMPARE(settings.save_main_window({4000, 700, false}), niratan::settings::StoreError::none);
    QQmlApplicationEngine engine;
    auto* window = niratan::test::load_main_window(engine);
    QVERIFY(window != nullptr && QTest::qWaitForWindowExposed(window));
    QCOMPARE(window->size(), standard);
}

int main(int argc, char* argv[]) {
    // Two screens side by side: a 1506x941 panel and a 1456x786 display to
    // its right, the layout a laptop with a streamed second screen reports.
    QTemporaryDir config_dir;
    if (!config_dir.isValid()) {
        return 1;
    }
    const QString config_path = config_dir.filePath(QStringLiteral("screens.json"));
    QFile config(config_path);
    if (!config.open(QIODevice::WriteOnly)) {
        return 1;
    }
    config.write(R"({"screens": [
        {"name": "eDP-2", "x": 0, "y": 0, "width": 1506, "height": 941,
         "logicalDpi": 96, "logicalBaseDpi": 96, "dpr": 1},
        {"name": "Virtual-1", "x": 1506, "y": 0, "width": 1456, "height": 786,
         "logicalDpi": 96, "logicalBaseDpi": 96, "dpr": 1}]})");
    config.close();
    qputenv("QT_QPA_PLATFORM", "offscreen:configfile=" + config_path.toUtf8());

    QGuiApplication app(argc, argv);
    niratan::test::configure_qml_test_app();

    VideoWindowScreensTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_video_window_screens.moc"
