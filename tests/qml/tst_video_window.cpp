// SPDX-License-Identifier: GPL-3.0-or-later
//
// The dedicated Video window, following NativeMac/VideoWindowPresenter.swift
// (`VideoWindowGeometry`, `makeWindow`, `defaultVideoWindowFrame`, `open`,
// `windowWillClose`) and Features/Video/VideoWindowCoordinator.swift
// (`requestOpen`, `sessionID`, `windowDidAppear`, `windowDidDisappear`), with
// the empty and loading surfaces of Features/Video/VideoPlayerScreen.swift
// `videoSurface`.
//
// The tests cover the window contract from script/test_video_window_contract.swift
// (minimum and default size, no maximum, one window re-used for later opens),
// the library handoff, close/unload/refresh and the no-video copy. They assert
// loading, fit and wiring only, never a numeric layout value.
//
// The data root is a temporary directory with generated videos, a bound
// subtitle and saved playback positions, as in the library view tests.

#include "video_window_fixture.h"

#include "services/player/video_settings.h"
#include "services/storage/app_roots.h"

#include <QGuiApplication>
#include <QMetaObject>
#include <QObject>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QScreen>
#include <QWindow>
#include <QUrl>
#include <QTest>

#include <algorithm>
#include <clocale>
#include <cmath>

namespace {

QStringList g_warnings;
QtMessageHandler g_previous_handler = nullptr;

void collect_qml_messages(QtMsgType type, const QMessageLogContext& context,
                          const QString& message) {
    if (type == QtWarningMsg || type == QtCriticalMsg) {
        const QString category = QString::fromUtf8(context.category ? context.category : "");
        if (category.startsWith(QStringLiteral("qml")) ||
            message.startsWith(QStringLiteral("QML")) || message.contains(QStringLiteral(".qml"))) {
            g_warnings.append(message);
        }
    }
    if (g_previous_handler != nullptr) {
        g_previous_handler(type, context, message);
    }
}

QString warnings_after(const QString& label) {
    QTest::qWait(50);
    QString report;
    if (!g_warnings.isEmpty()) {
        report = label + QStringLiteral(":\n") + g_warnings.join('\n');
    }
    g_warnings.clear();
    return report;
}

void collect_visual_texts(QQuickItem* item, QStringList& texts) {
    const QVariant text = item->property("text");
    if (text.isValid() && !text.toString().isEmpty()) {
        texts.append(text.toString());
    }
    for (QQuickItem* child : item->childItems()) {
        collect_visual_texts(child, texts);
    }
}

QStringList visual_texts(QQuickItem* page) {
    QStringList texts;
    collect_visual_texts(page, texts);
    return texts;
}

QQuickItem* item_named(QQuickItem* root, const QString& name) {
    QList<QQuickItem*> found;
    if (root != nullptr) {
        niratan::test::collect_named(root, name, found);
    }
    return found.isEmpty() ? nullptr : found.first();
}

using niratan::test::card_with_id;
using niratan::test::click;
using niratan::test::load_main_window;
using niratan::test::warmed_video_window;
using Fixture = niratan::test::VideoFixture;

Fixture make_fixture(const QString& base) {
    return niratan::test::make_video_fixture(base);
}

}  // namespace

class VideoWindowTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void main_window_video_section_has_no_player();
    void video_window_geometry_follows_swift();
    void video_window_is_its_own_full_screen();
    void opening_reuses_one_window_and_passes_the_request();
    void opening_from_beginning_passes_the_flag();
    void closing_unloads_and_refreshes_the_library();
    void closing_resets_the_player_and_reopening_shows_only_the_new_clip();
    void empty_window_shows_the_no_video_copy();
    void window_fits_the_video_aspect();
    void manual_resize_stays_and_restore_refits_data();
    void manual_resize_stays_and_restore_refits();
    void reopening_restores_maximized_or_the_default_frame_data();
    void reopening_restores_maximized_or_the_default_frame();
    void leaving_full_screen_returns_to_maximized();
    void opening_over_a_minimized_window_keeps_it_maximized();
    void opening_a_video_suspends_library_thumbnails_and_closing_resumes();
};

void VideoWindowTest::initTestCase() {
    g_previous_handler = qInstallMessageHandler(collect_qml_messages);
}

// B1: the Video section is the library; no player lives in the main window.
void VideoWindowTest::main_window_video_section_has_no_player() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    make_fixture(root.path());

    QQmlApplicationEngine engine;
    auto* window = load_main_window(engine);
    QVERIFY2(window != nullptr, "MainWindow was not created");
    QVERIFY(QTest::qWaitForWindowExposed(window));
    window->setProperty("sectionIndex", 2);
    QTRY_VERIFY(window->findChild<QObject*>(QStringLiteral("videoLibraryModel")) != nullptr);

    QVERIFY2(item_named(window->contentItem(), QStringLiteral("videoPlayerPage")) == nullptr,
             "the main window still hosts the player");
    QVERIFY2(warmed_video_window(window) != nullptr, "the Video window is not declared");

    const QString warnings = warnings_after(QStringLiteral("MainWindow"));
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings));
}

// B3: title, default size scaled to the screen, centring, minimum and no
// maximum (VideoWindowGeometry, defaultVideoWindowFrame, makeWindow).
void VideoWindowTest::video_window_geometry_follows_swift() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    make_fixture(root.path());

    QQmlApplicationEngine engine;
    auto* window = load_main_window(engine);
    QVERIFY(window != nullptr);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    auto* video = warmed_video_window(window);
    QVERIFY2(video != nullptr, "the Video window is not declared");

    QCOMPARE(video->title(), QStringLiteral("Video"));
    QCOMPARE(video->minimumWidth(), 285);
    QCOMPARE(video->minimumHeight(), 120);
    QCOMPARE(video->maximumWidth(), 16777215);
    QCOMPARE(video->maximumHeight(), 16777215);

    const QRect available = QGuiApplication::primaryScreen()->availableGeometry();
    const double scale =
        std::min({1.0, double(available.width()) / 1132.0, double(available.height()) / 637.0});
    // The window applies its default frame one event-loop pass after creation.
    QTRY_VERIFY2(
        std::abs(video->width() - 1132.0 * scale) <= 1.0,
        qPrintable(
            QStringLiteral("width %1, expected %2").arg(video->width()).arg(1132.0 * scale)));
    QTRY_VERIFY2(
        std::abs(video->height() - 637.0 * scale) <= 1.0,
        qPrintable(
            QStringLiteral("height %1, expected %2").arg(video->height()).arg(637.0 * scale)));

    QVERIFY(QMetaObject::invokeMethod(video, "show"));
    QVERIFY(QTest::qWaitForWindowExposed(video));
    const QPointF screenCenter = QRectF(available).center();
    // Allow the offscreen frame origin offset and rounding to whole pixels.
    constexpr double centerTolerance = 2.5;
    QTRY_VERIFY2(
        std::abs(video->position().x() + video->width() / 2.0 - screenCenter.x()) <=
            centerTolerance,
        qPrintable(QStringLiteral("window is not centred: x %1").arg(video->position().x())));
    QTRY_VERIFY2(
        std::abs(video->position().y() + video->height() / 2.0 - screenCenter.y()) <=
            centerTolerance,
        qPrintable(QStringLiteral("window is not centred: y %1").arg(video->position().y())));

    // The closed window keeps Swift's minimum. Opening the Inspector grows a
    // shorter window to the Linux reachability minimum; closing restores only
    // the minimum, not the user's previous height.
    auto* player = video->findChild<QQuickItem*>(QStringLiteral("videoPlayerPage"));
    QVERIFY(player != nullptr);
    video->setHeight(120);
    QTRY_COMPARE(video->height(), 120);
    QVERIFY(QMetaObject::invokeMethod(player, "toggleInspector"));
    QTRY_COMPARE(video->minimumHeight(), 360);
    QTRY_COMPARE(video->height(), 360);
    QVERIFY(QMetaObject::invokeMethod(player, "toggleInspector"));
    QTRY_COMPARE(video->minimumHeight(), 120);
    QCOMPARE(video->height(), 360);
}

// B2: a from-beginning open carries the flag through the window request.
void VideoWindowTest::opening_from_beginning_passes_the_flag() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const Fixture fixture = make_fixture(root.path());

    QQmlApplicationEngine engine;
    auto* window = load_main_window(engine);
    QVERIFY(window != nullptr);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    window->setProperty("sectionIndex", 2);
    QQuickItem* card = nullptr;
    QTRY_VERIFY((card = card_with_id(window->contentItem(), fixture.alpha)) != nullptr);
    QVERIFY(QMetaObject::invokeMethod(card, "contextMenuRequested",
                                      Q_ARG(QPointF, card->boundingRect().center())));
    QObject* menu = nullptr;
    QTRY_VERIFY((menu = window->findChild<QObject*>(QStringLiteral("videoContextMenu"))) !=
                nullptr);
    QTRY_VERIFY(menu->property("visible").toBool());
    QQuickItem* play_from_beginning = nullptr;
    QVERIFY(QMetaObject::invokeMethod(
        menu, "itemAt", Q_RETURN_ARG(QQuickItem*, play_from_beginning), Q_ARG(int, 0)));
    QVERIFY(play_from_beginning != nullptr);
    QCOMPARE(play_from_beginning->property("text").toString(),
             QStringLiteral("Play from Beginning"));
    QVERIFY(QMetaObject::invokeMethod(play_from_beginning, "triggered"));

    auto* video = warmed_video_window(window);
    QVERIFY(video != nullptr);
    QTRY_VERIFY(video->isVisible());
    QQuickItem* player = nullptr;
    QTRY_VERIFY((player = video->findChild<QQuickItem*>(QStringLiteral("videoPlayerPage"))) !=
                nullptr);
    QCOMPARE(player->property("startFromBeginning").toBool(), true);
    QTRY_COMPARE(player->property("videoFile").toUrl(), QUrl::fromLocalFile(fixture.alpha));
}

// B4, B8: the page's full-screen toggle drives the Video window and leaves
// the main window alone.
void VideoWindowTest::video_window_is_its_own_full_screen() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const Fixture fixture = make_fixture(root.path());

    QQmlApplicationEngine engine;
    auto* window = load_main_window(engine);
    QVERIFY(window != nullptr);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    window->setProperty("sectionIndex", 2);
    QQuickItem* card = nullptr;
    QTRY_VERIFY((card = card_with_id(window->contentItem(), fixture.alpha)) != nullptr);
    auto* video = warmed_video_window(window);
    QVERIFY(video != nullptr);
    click(card);
    QTRY_VERIFY(video->isVisible());
    QQuickItem* player = nullptr;
    QTRY_VERIFY((player = video->findChild<QQuickItem*>(QStringLiteral("videoPlayerPage"))) !=
                nullptr);

    QCOMPARE(player->window(), video);
    QCOMPARE(int(window->visibility()), int(QWindow::Windowed));
    QVERIFY(QMetaObject::invokeMethod(player, "toggleFullScreen"));
    QTRY_COMPARE(int(video->visibility()), int(QWindow::FullScreen));
    QCOMPARE(int(window->visibility()), int(QWindow::Windowed));
    QVERIFY(QMetaObject::invokeMethod(player, "toggleFullScreen"));
    QTRY_COMPARE(int(video->visibility()), int(QWindow::Windowed));
    QCOMPARE(int(window->visibility()), int(QWindow::Windowed));
}

// B2, B5: an open shows the window with the path, subtitle and flag; a second
// open replaces the media in the same window.
void VideoWindowTest::opening_reuses_one_window_and_passes_the_request() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const Fixture fixture = make_fixture(root.path());

    QQmlApplicationEngine engine;
    auto* window = load_main_window(engine);
    QVERIFY(window != nullptr);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    window->setProperty("sectionIndex", 2);
    QQuickItem* card = nullptr;
    QTRY_VERIFY((card = card_with_id(window->contentItem(), fixture.alpha)) != nullptr);

    auto* video = warmed_video_window(window);
    QVERIFY(video != nullptr);
    click(card);
    QTRY_VERIFY(video->isVisible());

    QQuickItem* player = nullptr;
    QTRY_VERIFY((player = video->findChild<QQuickItem*>(QStringLiteral("videoPlayerPage"))) !=
                nullptr);
    QCOMPARE(player->property("initialVideoUrl").toUrl(), QUrl::fromLocalFile(fixture.alpha));
    QCOMPARE(player->property("initialSubtitleUrl").toUrl(), QUrl::fromLocalFile(fixture.subtitle));
    QCOMPARE(player->property("startFromBeginning").toBool(), false);
    QTRY_COMPARE(player->property("videoFile").toUrl(), QUrl::fromLocalFile(fixture.alpha));
    QTRY_COMPARE(player->property("pendingSubtitleUrl").toUrl(),
                 QUrl::fromLocalFile(fixture.subtitle));

    QQuickItem* second = nullptr;
    QTRY_VERIFY((second = card_with_id(window->contentItem(), fixture.beta)) != nullptr);
    click(second);
    QTRY_COMPARE(player->property("videoFile").toUrl(), QUrl::fromLocalFile(fixture.beta));
    QTRY_VERIFY(player->property("pendingSubtitleUrl").toUrl().toString().isEmpty());
    QCOMPARE(window->findChildren<QQuickWindow*>(QStringLiteral("videoWindow")).size(), 1);
    QCOMPARE(video->findChildren<QQuickItem*>(QStringLiteral("videoPlayerPage")).size(), 1);
}

// B6: closing hides the window, unloads the player and refreshes the library's
// playback history while the Video section keeps its mode.
void VideoWindowTest::closing_unloads_and_refreshes_the_library() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const Fixture fixture = make_fixture(root.path());

    QQmlApplicationEngine engine;
    auto* window = load_main_window(engine);
    QVERIFY(window != nullptr);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    window->setProperty("sectionIndex", 2);
    QObject* model = window->findChild<QObject*>(QStringLiteral("videoLibraryModel"));
    QVERIFY(model != nullptr);
    QVERIFY(model->setProperty("displayMode", QStringLiteral("all")));
    QVERIFY(model->setProperty("sortOption", QStringLiteral("title")));
    QQuickItem* card = nullptr;
    QTRY_VERIFY((card = card_with_id(window->contentItem(), fixture.alpha)) != nullptr);
    const QString alpha_id = card->property("rowID").toString();
    auto* video = warmed_video_window(window);
    QVERIFY(video != nullptr);
    click(card);
    QTRY_VERIFY(video->isVisible());

    QQuickItem* player = nullptr;
    QTRY_VERIFY((player = video->findChild<QQuickItem*>(QStringLiteral("videoPlayerPage"))) !=
                nullptr);
    QVERIFY(QMetaObject::invokeMethod(player, "toggleFullScreen"));
    QTRY_COMPARE(int(video->visibility()), int(QWindow::FullScreen));
    QVERIFY(model->setProperty("layoutMode", QStringLiteral("list")));
    niratan::player::PlaybackHistory history(niratan::storage::data_root() /
                                             "video_playback_history.json");
    history.save(fixture.alpha, 50, 100);

    QVERIFY(QMetaObject::invokeMethod(video, "close"));
    QTRY_VERIFY(!video->isVisible());
    QTRY_VERIFY(!(video->windowStates() & Qt::WindowFullScreen));
    QCOMPARE(model->property("displayMode").toString(), QStringLiteral("all"));
    QCOMPARE(model->property("sortOption").toString(), QStringLiteral("title"));
    QCOMPARE(model->property("layoutMode").toString(), QStringLiteral("list"));
    QCOMPARE(model->property("selectedItemID").toString(), alpha_id);
    QTRY_VERIFY(player->property("videoFile").toUrl().toString().isEmpty());
    QTRY_VERIFY(visual_texts(window->contentItem()).contains(QStringLiteral("0:50 left")));
    QVERIFY2(window->isVisible(), "closing the Video window hid the main window");
    QVERIFY(window->findChild<QObject*>(QStringLiteral("videoLibraryModel")) != nullptr);
}

// B6: closing resets every per-video state; reopening shows only the new
// clip in the same window.
void VideoWindowTest::closing_resets_the_player_and_reopening_shows_only_the_new_clip() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const Fixture fixture = make_fixture(root.path());

    QQmlApplicationEngine engine;
    auto* window = load_main_window(engine);
    QVERIFY(window != nullptr);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    window->setProperty("sectionIndex", 2);

    QQuickItem* alpha = nullptr;
    QTRY_VERIFY((alpha = card_with_id(window->contentItem(), fixture.alpha)) != nullptr);
    auto* video = warmed_video_window(window);
    QVERIFY(video != nullptr);
    click(alpha);
    QTRY_VERIFY(video->isVisible());

    QQuickItem* player = nullptr;
    QTRY_VERIFY((player = video->findChild<QQuickItem*>(QStringLiteral("videoPlayerPage"))) !=
                nullptr);
    QTRY_COMPARE(player->property("videoFile").toUrl(), QUrl::fromLocalFile(fixture.alpha));
    QCOMPARE(player->property("pendingSubtitleUrl").toUrl(), QUrl::fromLocalFile(fixture.subtitle));

    // Per-video and transient state that must not survive the close.
    player->setProperty("studyOpen", true);
    player->setProperty("speedPanelOpen", true);
    player->setProperty("osdTitle", QStringLiteral("alpha title"));
    player->setProperty("osdValue", QStringLiteral("alpha value"));
    QObject* error_dialog = nullptr;
    for (QObject* candidate : player->findChildren<QObject*>()) {
        if (candidate->metaObject()->indexOfMethod("showError(QString)") >= 0) {
            error_dialog = candidate;
            break;
        }
    }
    QVERIFY2(error_dialog != nullptr, "the player has no error alert");
    QVERIFY(QMetaObject::invokeMethod(error_dialog, "showError",
                                      Q_ARG(QString, QStringLiteral("alpha failure"))));
    QTRY_VERIFY(error_dialog->property("visible").toBool());

    QVERIFY(QMetaObject::invokeMethod(video, "close"));
    QTRY_VERIFY(!video->isVisible());
    QTRY_VERIFY(player->property("videoFile").toUrl().toString().isEmpty());
    QVERIFY(player->property("pendingSubtitleUrl").toUrl().toString().isEmpty());
    QCOMPARE(player->property("studyOpen").toBool(), false);
    QCOMPARE(player->property("speedPanelOpen").toBool(), false);
    QVERIFY(player->property("osdTitle").toString().isEmpty());
    QVERIFY(player->property("osdValue").toString().isEmpty());
    QTRY_VERIFY(!error_dialog->property("visible").toBool());

    QQuickItem* beta = nullptr;
    QTRY_VERIFY((beta = card_with_id(window->contentItem(), fixture.beta)) != nullptr);
    click(beta);
    QTRY_VERIFY(video->isVisible());
    QCOMPARE(window->findChildren<QQuickWindow*>(QStringLiteral("videoWindow")).size(), 1);
    QTRY_COMPARE(video->findChildren<QQuickItem*>(QStringLiteral("videoPlayerPage")).size(), 1);
    QQuickItem* reopened = video->findChild<QQuickItem*>(QStringLiteral("videoPlayerPage"));
    QVERIFY(reopened != nullptr);
    QTRY_COMPARE(reopened->property("videoFile").toUrl(), QUrl::fromLocalFile(fixture.beta));
    QVERIFY(reopened->property("pendingSubtitleUrl").toUrl().toString().isEmpty());
    QCOMPARE(reopened->property("studyOpen").toBool(), false);
    QCOMPARE(reopened->property("speedPanelOpen").toBool(), false);
    QVERIFY(reopened->property("osdTitle").toString().isEmpty());
    QVERIFY(reopened->property("osdValue").toString().isEmpty());

    int visible_windows = 0;
    for (QWindow* top : QGuiApplication::topLevelWindows()) {
        if (top->objectName() == QStringLiteral("videoWindow") && top->isVisible()) {
            ++visible_windows;
        }
    }
    QCOMPARE(visible_windows, 1);
}

// B7: with no video the window draws the Swift empty copy and its action.
void VideoWindowTest::empty_window_shows_the_no_video_copy() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const Fixture fixture = make_fixture(root.path());

    QQmlApplicationEngine engine;
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/shell/VideoWindow.qml")));
    auto* video = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));
    QVERIFY(video != nullptr);
    QCOMPARE(video->objectName(), QStringLiteral("videoWindow"));
    QVERIFY(QMetaObject::invokeMethod(video, "show"));
    QVERIFY(QTest::qWaitForWindowExposed(video));

    const QStringList texts = visual_texts(video->contentItem());
    QVERIFY2(texts.contains(QStringLiteral("No Video Open")),
             qPrintable(texts.join(QStringLiteral(" | "))));
    QVERIFY2(texts.contains(QStringLiteral("Open a local video file to start watching.")),
             "the empty description is missing");
    QQuickItem* empty = item_named(video->contentItem(), QStringLiteral("playerEmptyState"));
    QVERIFY2(empty != nullptr, "the empty state is missing");
    QVERIFY(empty->isVisible());
    QQuickItem* loading = item_named(video->contentItem(), QStringLiteral("loadingOverlay"));
    QVERIFY2(loading != nullptr, "the loading overlay is missing");
    QVERIFY2(!loading->isVisible(), "the loading overlay shows without an open");
    QVERIFY2(!texts.contains(QStringLiteral("Video Settings")),
             "the Swift empty view has no Video Settings control");
    QVERIFY2(std::none_of(texts.cbegin(), texts.cend(),
                          [](const QString& text) {
                              return text.startsWith(QStringLiteral("Supported files:"));
                          }),
             "the Swift empty view has no supported-file list");
    QQuickItem* open_button = item_named(video->contentItem(), QStringLiteral("openVideoButton"));
    QVERIFY2(open_button != nullptr, "the Open Video action is missing");
    QVERIFY(QMetaObject::invokeMethod(open_button, "clicked"));
    QObject* picker = video->findChild<QObject*>(QStringLiteral("openVideoDialog"));
    QVERIFY2(picker != nullptr, "the Open Video picker is missing");
    picker->setProperty("selectedFile", QUrl::fromLocalFile(fixture.beta));
    QVERIFY(QMetaObject::invokeMethod(picker, "accepted"));
    QQuickItem* opened = nullptr;
    QTRY_VERIFY((opened = video->findChild<QQuickItem*>(QStringLiteral("videoPlayerPage"))) !=
                nullptr);
    QTRY_COMPARE(opened->property("videoFile").toUrl(), QUrl::fromLocalFile(fixture.beta));
    QTRY_VERIFY(!empty->isVisible());
}

// B6: the window follows the video aspect ratio when a ratio is known, keeps
// the top edge, respects the desktop area and the minimum frame, and leaves
// the geometry alone without a ratio.
void VideoWindowTest::window_fits_the_video_aspect() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());

    QQmlApplicationEngine engine;
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/shell/VideoWindow.qml")));
    auto* video = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));
    QVERIFY(video != nullptr);
    QVERIFY(QMetaObject::invokeMethod(video, "show"));
    QVERIFY(QTest::qWaitForWindowExposed(video));
    QQuickItem* player = video->findChild<QQuickItem*>(QStringLiteral("videoPlayerPage"));
    QVERIFY(player != nullptr);

    // No known ratio leaves the frame alone.
    const QSize original(video->width(), video->height());
    QVERIFY(QMetaObject::invokeMethod(video, "fitVideoWindow", Q_ARG(QVariant, 0.0),
                                      Q_ARG(QVariant, 340.0)));
    QCOMPARE(video->size(), original);

    const QRect available = QGuiApplication::primaryScreen()->availableGeometry();
    const double ratio = 16.0 / 9.0;
    const double top = video->y();
    QVERIFY(QMetaObject::invokeMethod(video, "fitVideoWindow", Q_ARG(QVariant, ratio),
                                      Q_ARG(QVariant, 340.0)));
    QTRY_VERIFY(video->height() >= 120);
    QVERIFY2(video->width() <= available.width(),
             qPrintable(QStringLiteral("width %1 exceeds the screen").arg(video->width())));
    QVERIFY2(video->height() <= available.height(),
             qPrintable(QStringLiteral("height %1 exceeds the screen").arg(video->height())));
    QVERIFY2(std::abs(video->width() - (video->height() * ratio + 340.0)) <= 1.5,
             qPrintable(QStringLiteral("%1x%2 does not keep 16:9 plus the sidebar")
                            .arg(video->width())
                            .arg(video->height())));
    QVERIFY2(std::abs(video->y() - top) <= available.height(),
             "the fit dropped the top edge off the window");

    // The minimum frame wins over a tiny fit.
    QVERIFY(QMetaObject::invokeMethod(video, "fitVideoWindow", Q_ARG(QVariant, 0.001),
                                      Q_ARG(QVariant, 0.0)));
    QTRY_VERIFY(video->width() >= 285);
    QTRY_VERIFY(video->height() >= 120);

    const QString warnings = warnings_after(QStringLiteral("Video aspect"));
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings));
}

void VideoWindowTest::manual_resize_stays_and_restore_refits_data() {
    QTest::addColumn<bool>("full_screen");
    QTest::newRow("maximize") << false;
    QTest::newRow("full screen") << true;
}

void VideoWindowTest::manual_resize_stays_and_restore_refits() {
    QFETCH(bool, full_screen);
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());

    QQmlApplicationEngine engine;
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/shell/VideoWindow.qml")));
    auto* video = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));
    QVERIFY(video != nullptr);
    video->show();
    QVERIFY(QTest::qWaitForWindowExposed(video));
    if (QGuiApplication::platformName() == QStringLiteral("wayland"))
        QVERIFY(QTest::qWaitForWindowActive(video));
    auto* mpv = video->findChild<QQuickItem*>(QStringLiteral("mpvItem"));
    QVERIFY(mpv != nullptr);
    const QSize manual_size(560, 300);
    video->resize(manual_size);
    QTRY_COMPARE(video->size(), manual_size);
    QVERIFY(mpv->setProperty("aspectRatio", QStringLiteral("4:3")));
    QTRY_COMPARE(video->size(), QSize(400, 300));

    // Deliver the content size a window manager would give after an edge drag.
    video->resize(manual_size);
    QTest::qWait(350);
    QCOMPARE(video->size(), manual_size);

    if (full_screen) {
        video->showFullScreen();
    } else {
        video->showMaximized();
    }
    QTRY_COMPARE(video->visibility(), full_screen ? QWindow::FullScreen : QWindow::Maximized);
    QTRY_VERIFY(video->size() != manual_size);
    if (QGuiApplication::platformName() == QStringLiteral("wayland")) {
        const QRect screen_area =
            full_screen ? video->screen()->geometry() : video->screen()->availableGeometry();
        QTRY_COMPARE(video->width(), screen_area.width());
    }
    const QSize state_size = video->size();
    QVERIFY(mpv->setProperty("aspectRatio", QStringLiteral("1:1")));
    QTest::qWait(50);
    QCOMPARE(video->size(), state_size);
    QVERIFY(mpv->setProperty("aspectRatio", QStringLiteral("4:3")));
    video->showNormal();
    QTRY_COMPARE(video->size(), QSize(400, 300));

    auto* player = video->findChild<QQuickItem*>(QStringLiteral("videoPlayerPage"));
    QVERIFY(player != nullptr);
    video->resize(manual_size);
    QTRY_COMPARE(video->size(), manual_size);
    QVERIFY(QMetaObject::invokeMethod(player, "videoLoaded"));
    QTRY_COMPARE(video->size(), QSize(400, 300));

    QVERIFY(QMetaObject::invokeMethod(player, "toggleTranscript"));
    const int sidebar_width = qRound(player->property("studySidebarFitWidth").toReal());
    QVERIFY(sidebar_width > 0);
    QTRY_COMPARE(video->size(), QSize(400 + sidebar_width, 300));
}

void VideoWindowTest::reopening_restores_maximized_or_the_default_frame_data() {
    QTest::addColumn<bool>("maximized");
    QTest::addColumn<bool>("full_screen");
    QTest::newRow("normal") << false << false;
    QTest::newRow("maximized") << true << false;
    QTest::newRow("full screen from normal") << false << true;
    QTest::newRow("full screen from maximized") << true << true;
}

// B6 with owner decisions D1-D3: a window closed while maximized comes back
// maximized, and one closed as a normal window comes back at
// defaultVideoWindowFrame centred on the main window's screen, as
// VideoWindowPresenter makes a fresh window after windowWillClose. Full screen
// is not remembered: closing in full screen restores the state it was entered
// from. Leaving the restored maximized state shows the default frame, which
// then follows the next video's aspect within the screen.
void VideoWindowTest::reopening_restores_maximized_or_the_default_frame() {
    QFETCH(bool, maximized);
    QFETCH(bool, full_screen);
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const Fixture fixture = make_fixture(root.path());

    QQmlApplicationEngine engine;
    auto* window = load_main_window(engine);
    QVERIFY(window != nullptr);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    auto* video = niratan::test::open_clip(window, fixture.alpha);
    QVERIFY(video != nullptr);
    const QSize manual_size(560, 300);
    video->resize(manual_size);
    QTRY_COMPARE(video->size(), manual_size);

    if (maximized) {
        video->showMaximized();
        QTRY_COMPARE(video->visibility(), QWindow::Maximized);
        QTRY_VERIFY(video->size() != manual_size);
    }
    if (full_screen) {
        auto* player = video->findChild<QQuickItem*>(QStringLiteral("videoPlayerPage"));
        QVERIFY(player != nullptr);
        QVERIFY(QMetaObject::invokeMethod(player, "toggleFullScreen"));
        QTRY_COMPARE(video->visibility(), QWindow::FullScreen);
    }
    // Deliver the platform's state change before the user closes the window.
    QTest::qWait(100);
    QVERIFY(QMetaObject::invokeMethod(video, "close"));
    QTRY_VERIFY(!video->isVisible());

    QVERIFY(niratan::test::open_clip(window, fixture.beta) == video);
    // The platform settles the shown window's state after a few event loop
    // passes; a stale or missing state shows within them.
    QTest::qWait(300);
    const QRect available = window->screen()->availableGeometry();
    if (maximized) {
        QCOMPARE(video->windowStates(), Qt::WindowStates(Qt::WindowMaximized));
        QCOMPARE(video->visibility(), QWindow::Maximized);
        QCOMPARE(video->screen(), window->screen());
        video->showNormal();
        QTRY_COMPARE(video->visibility(), QWindow::Windowed);
    } else {
        QCOMPARE(video->windowStates(), Qt::WindowStates(Qt::WindowNoState));
        QCOMPARE(video->visibility(), QWindow::Windowed);
    }

    const double scale =
        std::min({1.0, double(available.width()) / 1132.0, double(available.height()) / 637.0});
    QTRY_VERIFY2(std::abs(video->width() - 1132.0 * scale) <= 1.0 &&
                     std::abs(video->height() - 637.0 * scale) <= 1.0,
                 qPrintable(QStringLiteral("normal frame %1x%2, expected the default frame")
                                .arg(video->width())
                                .arg(video->height())));
    // Allow the offscreen frame origin offset and rounding to whole pixels.
    constexpr double centerTolerance = 2.5;
    const QPointF center = QRectF(available).center();
    QVERIFY2(
        std::abs(video->x() + video->width() / 2.0 - center.x()) <= centerTolerance &&
            std::abs(video->y() + video->height() / 2.0 - center.y()) <= centerTolerance,
        qPrintable(
            QStringLiteral("normal frame off centre at %1,%2").arg(video->x()).arg(video->y())));

    auto* mpv = video->findChild<QQuickItem*>(QStringLiteral("mpvItem"));
    QVERIFY(mpv != nullptr);
    QVERIFY(mpv->setProperty("aspectRatio", QStringLiteral("4:3")));
    QTRY_VERIFY2(
        std::abs(video->width() - video->height() * 4.0 / 3.0) <= 1.5,
        qPrintable(
            QStringLiteral("%1x%2 does not follow 4:3").arg(video->width()).arg(video->height())));
    QVERIFY(video->width() <= available.width() && video->height() <= available.height());
}

// Owner decision D3: full screen entered from maximized returns to maximized.
void VideoWindowTest::leaving_full_screen_returns_to_maximized() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const Fixture fixture = make_fixture(root.path());
    QQmlApplicationEngine engine;
    auto* window = load_main_window(engine);
    QVERIFY(window != nullptr);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    auto* video = niratan::test::open_clip(window, fixture.alpha);
    QVERIFY(video != nullptr);
    auto* player = video->findChild<QQuickItem*>(QStringLiteral("videoPlayerPage"));
    QVERIFY(player != nullptr);
    video->showMaximized();
    QTRY_COMPARE(video->visibility(), QWindow::Maximized);
    QVERIFY(QMetaObject::invokeMethod(player, "toggleFullScreen"));
    QTRY_COMPARE(video->visibility(), QWindow::FullScreen);
    QVERIFY(QMetaObject::invokeMethod(player, "toggleFullScreen"));
    QTRY_COMPARE(video->visibility(), QWindow::Maximized);
    QVERIFY(QMetaObject::invokeMethod(video, "close"));
    QTRY_VERIFY(!video->isVisible());
    QVERIFY(niratan::test::open_clip(window, fixture.beta) == video);
    QTest::qWait(300);
    QCOMPARE(video->visibility(), QWindow::Maximized);
}

// Owner decision D1: an open over a minimized maximized window restores it
// maximized and keeps the stored state.
void VideoWindowTest::opening_over_a_minimized_window_keeps_it_maximized() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const Fixture fixture = make_fixture(root.path());
    QQmlApplicationEngine engine;
    auto* window = load_main_window(engine);
    QVERIFY(window != nullptr);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    auto* video = niratan::test::open_clip(window, fixture.alpha);
    QVERIFY(video != nullptr);
    video->showMaximized();
    QTRY_COMPARE(video->visibility(), QWindow::Maximized);
    video->showMinimized();
    QTRY_COMPARE(video->visibility(), QWindow::Minimized);
    QVERIFY(niratan::test::open_clip(window, fixture.beta) == video);
    QTRY_COMPARE(video->visibility(), QWindow::Maximized);
    QVERIFY(niratan::player::load_video_settings(niratan::storage::data_root())
                .value(QStringLiteral("videoWindowMaximized"))
                .toBool());
}

// B6, B7: a Video session suspends the library's poster generation from the
// open request until the window closes, and the main window sees the flag.
void VideoWindowTest::opening_a_video_suspends_library_thumbnails_and_closing_resumes() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const Fixture fixture = make_fixture(root.path());

    QQmlApplicationEngine engine;
    auto* window = load_main_window(engine);
    QVERIFY(window != nullptr);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    window->setProperty("sectionIndex", 2);
    QObject* model = window->findChild<QObject*>(QStringLiteral("videoLibraryModel"));
    QVERIFY(model != nullptr);
    QVERIFY(model->setProperty("displayMode", QStringLiteral("all")));
    QVERIFY(!model->property("thumbnailsSuspended").toBool());

    QQuickItem* card = nullptr;
    QTRY_VERIFY((card = card_with_id(window->contentItem(), fixture.alpha)) != nullptr);
    auto* video = warmed_video_window(window);
    QVERIFY(video != nullptr);
    click(card);
    QTRY_VERIFY(video->isVisible());
    QQuickItem* player = nullptr;
    QTRY_VERIFY((player = video->findChild<QQuickItem*>(QStringLiteral("videoPlayerPage"))) !=
                nullptr);
    QTRY_COMPARE(player->property("videoFile").toUrl(), QUrl::fromLocalFile(fixture.alpha));
    QTRY_VERIFY(player->property("videoSessionActive").toBool());
    QTRY_VERIFY(video->property("videoSessionActive").toBool());
    QTRY_VERIFY(model->property("thumbnailsSuspended").toBool());

    QVERIFY(QMetaObject::invokeMethod(video, "close"));
    QTRY_VERIFY(!video->isVisible());
    QTRY_VERIFY(!player->property("videoSessionActive").toBool());
    QTRY_VERIFY(!video->property("videoSessionActive").toBool());
    QTRY_VERIFY(!model->property("thumbnailsSuspended").toBool());
    QVERIFY(window->isVisible());

    const QString warnings = warnings_after(QStringLiteral("Video session"));
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings));
    engine.clearComponentCache();
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    QGuiApplication::setApplicationName(QStringLiteral("NiratanTest"));
    QGuiApplication::setOrganizationName(QStringLiteral("niratan"));
    QQuickStyle::setStyle(QStringLiteral("NiratanStyle"));

    VideoWindowTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_video_window.moc"
