// SPDX-License-Identifier: GPL-3.0-or-later
//
// Flow: Find Subtitles Online in the real Video window, with a clip mpv loads
// and a local stand-in for Jimaku. The panel is opened with a click and the
// subtitle downloaded from the keyboard; the file becomes the selected track
// and is again after reopening, with remembered positions and without. While the
// panel is open neither a key nor a click reaches the player; once it is closed
// they do.

#include "data_root.h"
#include "mpv_media.h"

#include "../jimaku/jimaku_stub.h"
#include "../support/qml_test_app.h"
#include "../support/quick_items.h"
#include "services/jimaku/jimaku_account.h"
#include "services/storage/app_roots.h"
#include "services/storage/json_file.h"

#include <QDir>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>
#include <QtWebEngineQuick/QtWebEngineQuick>

using niratan::jimaku::Account;
using niratan::test::find_type;
using niratan::test::item_named;
using niratan::test::mpv_property;
using niratan::test::shown_item_named;
using niratan::test::sub_track_id;

namespace {

constexpr int kLoadTimeoutMs = 15000;

void click(QQuickWindow* window, QQuickItem* item) {
    QVERIFY(item != nullptr);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                      item->mapToScene(item->boundingRect().center()).toPoint());
}

}  // namespace

class SubtitleSearchFlowTest : public QObject {
    Q_OBJECT

   private slots:
    void a_downloaded_subtitle_is_selected_and_stays();
};

void SubtitleSearchFlowTest::a_downloaded_subtitle_is_selected_and_stays() {
    niratan::test::JimakuStub stub;
    const auto account = Account::shared(stub.url());
    QVERIFY(account->store().key_file().save("valid"));
    stub.replies.insert("/api/entries/search", {"[]"});
    stub.replies.insert("/api/entries/search?query=Shirokuma Cafe&anime=true",
                        {R"([{"id":7,"name":"Shirokuma Cafe","flags":{"anime":true}}])"});
    stub.replies.insert("/api/entries/7", {R"({"id":7,"name":"Shirokuma Cafe"})"});
    stub.set_files({"Shirokuma Cafe - 05.ja.srt", "Shirokuma Cafe - 05.srt"},
                   "1\n00:00:00,000 --> 00:00:09,000\n星が見える\n");

    const QString root = QString::fromStdString(niratan::storage::data_root().string());
    const QString folder = QDir(root).filePath(QStringLiteral("Shirokuma Cafe"));
    QVERIFY(QDir().mkpath(folder));
    const QByteArray clip = niratan::test::silent_wav();
    const QString video = niratan::test::write_media(folder + "/Shirokuma Cafe - 05.mkv", clip);
    const QString other = niratan::test::write_media(folder + "/Shirokuma Cafe - 06.mkv", clip);

    QQmlApplicationEngine engine;
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/shell/VideoWindow.qml")));
    QVERIFY(!engine.rootObjects().isEmpty());
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst());
    QVERIFY(window != nullptr);
    const auto open = [window](const QString& path) {
        QVERIFY(QMetaObject::invokeMethod(
            window, "openVideo", Q_ARG(QVariant, QVariant(QUrl::fromLocalFile(path))),
            Q_ARG(QVariant, QVariant(QUrl())), Q_ARG(QVariant, QVariant(false))));
    };
    open(video);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    window->resize(1132, 800);
    QQuickItem* page = item_named(window->contentItem(), QStringLiteral("videoPlayerPage"));
    QQuickItem* mpv = find_type(window->contentItem(), QLatin1StringView("MpvItem"));
    QVERIFY(page != nullptr && mpv != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(mpv->property("loaded").toBool(), kLoadTimeoutMs);
    QVERIFY(mpv->setProperty("paused", true));

    QVERIFY(QMetaObject::invokeMethod(page, "toggleInspector"));
    // The Inspector slides in, so its button is still for two frames first.
    QTRY_VERIFY(item_named(page, "videoInspectorPanel")->opacity() == 1);
    QTest::qWait(400);
    click(window, shown_item_named(page, "inspectorFindSubtitles"));
    QTRY_VERIFY(shown_item_named(window->contentItem(), "subtitleSearchDownload"));

    // M mutes and Space pauses the player; neither may from here.
    const QString muted = mpv_property(mpv, "mute");
    QTest::keyClick(window, Qt::Key_M);
    QTest::keyClick(window, Qt::Key_Space);
    click(window,
          shown_item_named(window->contentItem(), "subtitleSearchNotice")
              ? shown_item_named(window->contentItem(), "subtitleSearchNotice")
              : shown_item_named(window->contentItem(), "subtitleSearchFile"));
    QCOMPARE(mpv_property(mpv, "mute"), muted);
    QVERIFY(mpv->property("paused").toBool());

    // Tab reaches the first Download, which is the one marked Japanese.
    QQuickItem* download = shown_item_named(window->contentItem(), "subtitleSearchDownload");
    QVERIFY(download->property("prominent").toBool());
    for (int tabs = 0; tabs < 12 && !download->hasActiveFocus(); ++tabs) {
        QTest::keyClick(window, Qt::Key_Tab);
    }
    QVERIFY(download->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Space);

    const auto saved = QStringLiteral("/Shirokuma Cafe - 05.ja.srt");
    QTRY_VERIFY(!sub_track_id(mpv, saved).isEmpty());
    QTRY_COMPARE(mpv_property(mpv, "sid"), sub_track_id(mpv, saved));
    QTRY_VERIFY(shown_item_named(window->contentItem(), "subtitleSearchDownload") == nullptr);
    QCOMPARE(QDir(folder).entryList({"*.srt"}), QStringList{saved.mid(1)});

    // The player has its shortcuts back.
    QTRY_VERIFY(page->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_M);
    QTRY_VERIFY(mpv_property(mpv, "mute") != muted);

    const auto selected_after_reopening = [&] {
        open(other);
        QTRY_VERIFY_WITH_TIMEOUT(mpv->property("loaded").toBool(), kLoadTimeoutMs);
        QTRY_COMPARE(mpv_property(mpv, "sid"), QStringLiteral("no"));
        open(video);
        QTRY_VERIFY_WITH_TIMEOUT(mpv->property("loaded").toBool(), kLoadTimeoutMs);
        QTRY_VERIFY(!sub_track_id(mpv, saved).isEmpty());
        QTRY_COMPARE(mpv_property(mpv, "sid"), sub_track_id(mpv, saved));
    };
    selected_after_reopening();

    const auto settings_file = niratan::storage::data_root() / "settings.json";
    QJsonObject settings = niratan::storage::read_json_file(settings_file).document.object();
    settings.insert(QStringLiteral("videoRememberPlaybackPosition"), false);
    QVERIFY(niratan::storage::write_json_file(settings_file, QJsonDocument(settings)));
    QVERIFY(QMetaObject::invokeMethod(mpv, "reloadVideoSettings"));
    selected_after_reopening();

    // Escape closes the panel, and another video does.
    const auto show_panel = [&] {
        QVERIFY(QMetaObject::invokeMethod(item_named(page, "videoInspectorPanel"),
                                          "findSubtitlesRequested"));
        QTRY_VERIFY(shown_item_named(window->contentItem(), "subtitleSearchFile"));
    };
    show_panel();
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!shown_item_named(window->contentItem(), "subtitleSearchFile"));
    show_panel();
    open(other);
    QTRY_VERIFY(!shown_item_named(window->contentItem(), "subtitleSearchFile"));

    // Without a key the panel leads to Settings.
    QVERIFY(account->store().key_file().clear());
    QTRY_VERIFY_WITH_TIMEOUT(mpv->property("loaded").toBool(), kLoadTimeoutMs);
    QSignalSpy settings_asked(window, SIGNAL(subtitleSettingsRequested(QString)));
    QVERIFY(QMetaObject::invokeMethod(item_named(page, "videoInspectorPanel"),
                                      "findSubtitlesRequested"));
    QTRY_VERIFY(shown_item_named(window->contentItem(), "subtitleSearchAction"));
    QTest::qWait(400);
    click(window, shown_item_named(window->contentItem(), "subtitleSearchAction"));
    QTRY_COMPARE(settings_asked.size(), 1);
}

int main(int argc, char* argv[]) {
    // Keep profile, cache, settings and temp paths out of the user's home.
    niratan::test::TempDataRoot data_root;
    if (!data_root.isValid()) {
        return 1;
    }

    // The offscreen platform would pick the software scene graph, where
    // MpvItem gets no render context and mpv never loads the file.
    qputenv("QT_QUICK_BACKEND", "rhi");
    qputenv("QSG_RHI_BACKEND", "opengl");
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    niratan::test::configure_qml_test_app();

    SubtitleSearchFlowTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_flow_subtitle_search.moc"
