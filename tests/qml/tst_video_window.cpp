// SPDX-License-Identifier: GPL-3.0-or-later
//
// The dedicated Video window: closing resets the player, and reopening shows
// only the new clip in the same window.
//
// The data root is a temporary directory with generated videos, a bound
// subtitle and saved playback positions, as in the library view tests.

#include "video_window_fixture.h"

#include "../support/qml_messages.h"
#include "../support/qml_test_app.h"

#include <QGuiApplication>
#include <QMetaObject>
#include <QObject>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QWindow>
#include <QUrl>
#include <QTest>

namespace {

using niratan::test::collect_qml_messages;
using niratan::test::g_previous_handler;

using niratan::test::click;
using niratan::test::open_card;
using niratan::test::show_main_window;
using niratan::test::wait_for_card;
using niratan::test::wait_for_player;
using Fixture = niratan::test::VideoFixture;

Fixture make_fixture(const QString& base) {
    return niratan::test::make_video_fixture(base);
}

}  // namespace

class VideoWindowTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void closing_resets_the_player_and_reopening_shows_only_the_new_clip();
};

void VideoWindowTest::initTestCase() {
    g_previous_handler = qInstallMessageHandler(collect_qml_messages);
}

// Closing resets every per-video state; reopening shows only the new
// clip in the same window.
void VideoWindowTest::closing_resets_the_player_and_reopening_shows_only_the_new_clip() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const Fixture fixture = make_fixture(root.path());

    QQmlApplicationEngine engine;
    QQuickWindow* window = nullptr;
    NIRATAN_SETUP(show_main_window(engine, window));
    window->setProperty("sectionIndex", 3);

    QQuickItem* alpha = nullptr;
    NIRATAN_SETUP(wait_for_card(window, fixture.alpha, alpha));
    QQuickWindow* video = nullptr;
    NIRATAN_SETUP(open_card(window, alpha, video));

    QQuickItem* player = nullptr;
    NIRATAN_SETUP(wait_for_player(video, player));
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
    NIRATAN_SETUP(wait_for_card(window, fixture.beta, beta));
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

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    niratan::test::configure_qml_test_app();

    VideoWindowTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_video_window.moc"
