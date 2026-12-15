// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Video window on a desktop with two screens, following
// NativeMac/VideoWindowPresenter.swift `defaultVideoWindowFrame` (the key
// window's screen's visibleFrame) and
// NativeMac/VideoWindowChromeController.swift `VideoWindowAspectLayout`
// (the fit is bounded by the window's own screen), with the owner's decision
// that a Video window closed while maximized comes back maximized, also after
// a restart, through settings.json's videoWindowMaximized.
//
// main() gives Qt's offscreen platform two side-by-side screens of different
// sizes, a laptop panel and a smaller second display, so a frame computed
// against the whole virtual desktop lands across or beyond a screen edge.

#include "video_window_fixture.h"

#include "services/player/video_settings.h"
#include "services/storage/app_roots.h"

#include <QByteArray>
#include <QFile>
#include <QGuiApplication>
#include <QMetaObject>
#include <QObject>
#include <QQmlApplicationEngine>
#include <QQuickItem>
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
    void default_frame_lands_on_the_main_windows_screen();
    void aspect_fit_stays_within_its_screen();
    void maximized_state_survives_a_restart_on_its_screen();
};

void VideoWindowScreensTest::initTestCase() {
    QCOMPARE(QGuiApplication::screens().size(), 2);
    QVERIFY(screen_named(QStringLiteral("eDP-2")) != nullptr);
    QVERIFY(screen_named(QStringLiteral("Virtual-1")) != nullptr);
    QCOMPARE(screen_named(QStringLiteral("eDP-2"))->geometry(), QRect(0, 0, 1506, 941));
    QCOMPARE(screen_named(QStringLiteral("Virtual-1"))->geometry(), QRect(1506, 0, 1456, 786));
}

// The default frame is centred in the main window's screen, not in the
// virtual desktop that spans both.
void VideoWindowScreensTest::default_frame_lands_on_the_main_windows_screen() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const auto fixture = niratan::test::make_video_fixture(root.path());

    QQmlApplicationEngine engine;
    auto* window = niratan::test::load_main_window(engine);
    QVERIFY(window != nullptr);
    QScreen* second = screen_named(QStringLiteral("Virtual-1"));
    QVERIFY(second != nullptr);
    window->setScreen(second);
    window->setPosition(second->geometry().topLeft() + QPoint(40, 40));
    QVERIFY(QTest::qWaitForWindowExposed(window));
    QTRY_COMPARE(window->screen(), second);
    window->setProperty("sectionIndex", 2);
    QQuickItem* card = nullptr;
    QTRY_VERIFY((card = niratan::test::card_with_id(window->contentItem(), fixture.alpha)) !=
                nullptr);
    auto* video = niratan::test::warmed_video_window(window);
    QVERIFY(video != nullptr);
    niratan::test::click(card);
    QTRY_VERIFY(video->isVisible());
    QVERIFY(QTest::qWaitForWindowExposed(video));

    const QRect available = second->availableGeometry();
    QTRY_VERIFY2(
        available.contains(video->frameGeometry()),
        qPrintable(
            QStringLiteral("frame %1 is not on the main window's screen").arg(describe(video))));
    QCOMPARE(video->size(), QSize(1132, 637));
}

// Fitting a tall window to a wide video with the study sidebar keeps the
// frame within the window's own screen.
void VideoWindowScreensTest::aspect_fit_stays_within_its_screen() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());

    QQmlApplicationEngine engine;
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/shell/VideoWindow.qml")));
    auto* video = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));
    QVERIFY(video != nullptr);
    QScreen* first = screen_named(QStringLiteral("eDP-2"));
    QVERIFY(first != nullptr);
    video->setScreen(first);
    video->show();
    QVERIFY(QTest::qWaitForWindowExposed(video));
    QTRY_COMPARE(video->screen(), first);
    video->setHeight(900);
    QTRY_COMPARE(video->height(), 900);

    QVERIFY(QMetaObject::invokeMethod(video, "fitVideoWindow", Q_ARG(QVariant, 16.0 / 9.0),
                                      Q_ARG(QVariant, 340.0)));
    const QRect available = first->availableGeometry();
    QTRY_VERIFY2(available.contains(video->frameGeometry()),
                 qPrintable(QStringLiteral("fitted frame %1 leaves its screen %2x%3")
                                .arg(describe(video))
                                .arg(available.width())
                                .arg(available.height())));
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
    if (video == nullptr) {
        return nullptr;
    }
    // The platform settles the shown window's state after a few passes.
    QTest::qWait(300);
    return video;
}

bool stored_maximized() {
    return niratan::player::load_video_settings(niratan::storage::data_root())
        .value(QStringLiteral("videoWindowMaximized"))
        .toBool();
}

}  // namespace

// Owner decisions D1, D2 and D4: closing a maximized Video window stores the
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
        QCOMPARE(video->visibility(), QWindow::Windowed);
        video->showMaximized();
        QTRY_COMPARE(video->visibility(), QWindow::Maximized);
        QTRY_VERIFY(stored_maximized());
        QTest::qWait(100);
        QVERIFY(QMetaObject::invokeMethod(video, "close"));
        QTRY_VERIFY(!video->isVisible());
        QTRY_VERIFY(stored_maximized());
    }

    QQmlApplicationEngine engine;
    auto* video = open_video_on(engine, second, fixture.beta);
    QVERIFY(video != nullptr);
    QCOMPARE(video->visibility(), QWindow::Maximized);
    QCOMPARE(video->screen(), second);
    const QRect available = second->availableGeometry();
    QVERIFY2(available.contains(video->frameGeometry()),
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
    std::setlocale(LC_NUMERIC, "C");
    QGuiApplication::setApplicationName(QStringLiteral("NiratanTest"));
    QGuiApplication::setOrganizationName(QStringLiteral("niratan"));
    QQuickStyle::setStyle(QStringLiteral("NiratanStyle"));

    VideoWindowScreensTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_video_window_screens.moc"
