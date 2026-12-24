// SPDX-License-Identifier: GPL-3.0-or-later
//
// Flow: a season's subtitles from the real library window, against a local
// stand-in for Jimaku, while the player has the first video open. The menu of
// a video opens the plan, the keyboard changes a tick, and the download saves
// a file beside each ticked video. The open video keeps its position and shows
// the new subtitle when it is opened again. With an English profile the same
// menu asks SubDL: without a key the panel leads to its settings, and once a key
// is entered there it saves English subtitles.

#include "data_root.h"
#include "mpv_media.h"

#include "../subdl/subdl_stub.h"
#include "../support/click_ready.h"
#include "../support/qml_test_app.h"
#include "../support/quick_items.h"
#include "../support/shell_windows.h"
#include "services/jimaku/jimaku_account.h"
#include "services/player/playback_history.h"
#include "services/storage/app_roots.h"
#include "services/subdl/subdl_account.h"
#include "services/video/library_catalog.h"

#include <QDir>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTest>
#include <QtWebEngineQuick/QtWebEngineQuick>

using niratan::jimaku::Account;
using niratan::player::PlaybackHistory;
using niratan::test::find_type;
using niratan::test::items_named;
using niratan::test::mpv_property;
using niratan::test::shown_item_named;
using niratan::test::sub_track_id;

namespace {

constexpr int kLoadTimeoutMs = 15000;
constexpr int kVideoSection = 3;

void click(QQuickItem* item, Qt::MouseButton button = Qt::LeftButton) {
    QVERIFY(niratan::test::wait_until_clickable(item));
    QTest::mouseClick(item->window(), button, Qt::NoModifier,
                      item->mapToScene(item->boundingRect().center()).toPoint());
}

}  // namespace

class SeasonSubtitlesFlowTest : public QObject {
    Q_OBJECT

   private slots:
    void a_season_is_downloaded_from_the_library();
};

void SeasonSubtitlesFlowTest::a_season_is_downloaded_from_the_library() {
    niratan::test::JimakuStub stub;
    niratan::test::SubdlStub subdl;
    const auto subdl_account = niratan::subdl::Account::shared(subdl.url());
    const auto account = Account::shared(stub.url());
    QVERIFY(account->store().key_file().save("valid"));
    stub.replies.insert("/api/entries/search", {"[]"});
    stub.replies.insert("/api/entries/search?query=Shirokuma Cafe&anime=true",
                        {R"([{"id":7,"name":"Shirokuma Cafe","flags":{"anime":true}}])"});
    stub.set_files(
        {"Shirokuma Cafe - 01.ja.srt", "Shirokuma Cafe - 02.ja.srt", "Shirokuma Cafe - 03.ja.srt"},
        "1\n00:00:00,000 --> 00:00:09,000\n星が見える\n");

    const QString root = QString::fromStdString(niratan::storage::data_root().string());
    const QString folder = QDir(root).filePath(QStringLiteral("Anime/Shirokuma Cafe"));
    QVERIFY(QDir().mkpath(folder));
    QStringList videos;
    for (int episode = 1; episode <= 3; ++episode) {
        videos.append(niratan::test::write_media(
            folder + QStringLiteral("/Shirokuma Cafe - 0%1.mkv").arg(episode),
            niratan::test::silent_wav()));
    }
    {
        niratan::video::LibraryStore store;
        const auto source = store.add_source(QDir(root).filePath("Anime").toStdString());
        QVERIFY(store.scan_source(source.id));
    }

    QQmlApplicationEngine engine;
    QQmlComponent component(&engine);
    component.loadFromModule(QStringLiteral("Niratan"), QStringLiteral("MainWindow"));
    QVERIFY2(!component.isError(), qPrintable(component.errorString()));
    const std::unique_ptr<QObject> object(
        component.createWithInitialProperties({{QStringLiteral("sectionIndex"), kVideoSection}}));
    auto* window = qobject_cast<QQuickWindow*>(object.get());
    QVERIFY(window != nullptr);
    window->resize(1200, 860);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    QObject* library = nullptr;
    QTRY_VERIFY((library = window->findChild<QObject*>("videoLibraryModel")) != nullptr);
    QVERIFY(library->setProperty("displayMode", "series"));
    QTRY_VERIFY(shown_item_named(window->contentItem(), "videoCard"));

    // The player has the first video open, some way in.
    auto* player = niratan::test::shell_window(window, QStringLiteral("videoWindow"));
    QVERIFY(player != nullptr);
    const auto open = [player](const QString& path) {
        QVERIFY(QMetaObject::invokeMethod(
            player, "openVideo", Q_ARG(QVariant, QVariant(QUrl::fromLocalFile(path))),
            Q_ARG(QVariant, QVariant(QUrl())), Q_ARG(QVariant, QVariant(false))));
    };
    open(videos[0]);
    QQuickItem* mpv = find_type(player->contentItem(), QLatin1StringView("MpvItem"));
    QVERIFY(mpv != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(mpv->property("loaded").toBool(), kLoadTimeoutMs);
    QVERIFY(mpv->setProperty("paused", true));
    QVERIFY(QMetaObject::invokeMethod(mpv, "seek", Q_ARG(qreal, 5.0)));
    QTRY_VERIFY(mpv->property("position").toDouble() >= 4.9);

    window->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(window));
    click(shown_item_named(window->contentItem(), "videoCard"), Qt::RightButton);
    QTRY_VERIFY(shown_item_named(window->contentItem(), "seasonSubtitlesItem"));
    click(shown_item_named(window->contentItem(), "seasonSubtitlesItem"));

    const auto ticks = [window] {
        QList<bool> result;
        for (auto* tick : items_named(window->contentItem(), "seasonTick")) {
            result.append(tick->property("checked").toBool());
        }
        return result;
    };
    QTRY_COMPARE(ticks(), (QList{true, true, true}));
    QCOMPARE(window->findChild<QObject*>("seasonSubtitlesPanel")->property("subtitle"),
             "Shirokuma Cafe");
    QCOMPARE(QDir(folder).entryList({"*.srt"}), QStringList());

    // The keyboard stays on the box it changes.
    QQuickItem* third = items_named(window->contentItem(), "seasonTick").at(2);
    QVERIFY(niratan::test::wait_until_clickable(third));
    for (int tabs = 0; tabs < 20 && !third->hasActiveFocus(); ++tabs) {
        QTest::keyClick(window, Qt::Key_Tab);
    }
    QVERIFY(third->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Space);
    QCOMPARE(ticks(), (QList{true, true, false}));
    QVERIFY(third->hasActiveFocus());

    click(shown_item_named(window->contentItem(), "seasonDownload"));
    QTRY_VERIFY(shown_item_named(window->contentItem(), "seasonDone"));
    QCOMPARE(shown_item_named(window->contentItem(), "seasonSummary")->property("label"),
             "2 saved");
    QCOMPARE(QDir(folder).entryList({"*.srt"}),
             (QStringList{"Shirokuma Cafe - 01.ja.srt", "Shirokuma Cafe - 02.ja.srt"}));
    click(shown_item_named(window->contentItem(), "seasonDone"));
    QTRY_VERIFY(!shown_item_named(window->contentItem(), "seasonSummary"));

    // What the player saves on leaving the video keeps the new choice.
    open(videos[2]);
    QTRY_VERIFY_WITH_TIMEOUT(mpv->property("loaded").toBool(), kLoadTimeoutMs);
    const auto history = PlaybackHistory::at_data_root();
    QCOMPARE(history.subtitle_selection(videos[0]),
             niratan::player::SubtitleSelection(folder + "/Shirokuma Cafe - 01.ja.srt"));
    QVERIFY(history.state(videos[0])->position >= 4.9);
    QCOMPARE(history.subtitle_selection(videos[2]), std::nullopt);
    open(videos[0]);
    QTRY_VERIFY_WITH_TIMEOUT(mpv->property("loaded").toBool(), kLoadTimeoutMs);
    QTRY_VERIFY(!sub_track_id(mpv, "/Shirokuma Cafe - 01.ja.srt").isEmpty());
    QTRY_COMPARE(mpv_property(mpv, "sid"), sub_track_id(mpv, "/Shirokuma Cafe - 01.ja.srt"));

    // An English profile.
    const auto work = niratan::test::SubdlStub::work(7, "Shirokuma Cafe", 2012);
    subdl.replies.insert("/api/v2/me", {R"({"usage":{"downloads":{"remaining":50}}})"});
    subdl.set_works(work, {work});
    subdl.set_subtitles({niratan::test::SubdlStub::subtitle("a", "Shirokuma.Cafe.S01E01.WEB"),
                         niratan::test::SubdlStub::subtitle("b", "Shirokuma.Cafe.S01E02.WEB")});
    for (const auto* id : {"a", "b"}) {
        subdl.replies.insert(niratan::test::SubdlStub::download_path(id),
                             {niratan::test::SubdlStub::zip(
                                 {{"x.srt", "1\n00:00:00,000 --> 00:00:09,000\nHello\n"}})});
    }
    QVERIFY(niratan::test::use_profile(niratan::profiles::ContentLanguage::english));
    const auto open_panel = [window] {
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));
        QTRY_VERIFY(shown_item_named(window->contentItem(), "videoCard"));
        click(shown_item_named(window->contentItem(), "videoCard"), Qt::RightButton);
        QTRY_VERIFY(shown_item_named(window->contentItem(), "seasonSubtitlesItem"));
        click(shown_item_named(window->contentItem(), "seasonSubtitlesItem"));
    };
    open_panel();
    QTRY_VERIFY(shown_item_named(window->contentItem(), "subtitleSearchAction"));
    QCOMPARE(shown_item_named(window->contentItem(), "subtitleSites")->property("currentIndex"), 1);

    // The switch above goes to Jimaku and back.
    const auto sites = [window] {
        return items_named(shown_item_named(window->contentItem(), "subtitleSites"), "segment");
    };
    click(sites().at(0));
    QTRY_COMPARE(ticks().size(), 3);
    click(sites().at(1));
    QTRY_VERIFY(shown_item_named(window->contentItem(), "subtitleSearchAction"));

    click(shown_item_named(window->contentItem(), "subtitleSearchAction"));
    QTRY_VERIFY(shown_item_named(window->contentItem(), "subdlKeyField"));
    click(shown_item_named(window->contentItem(), "subdlKeyField"));
    for (const char letter : QByteArray("valid")) {
        QTest::keyClick(window, letter);
    }
    click(shown_item_named(window->contentItem(), "subdlConnectButton"));
    QTRY_VERIFY(shown_item_named(window->contentItem(), "subdlDisconnectButton"));
    QCOMPARE(subdl_account->store().key_file().key(), "valid");

    QVERIFY(window->setProperty("sectionIndex", kVideoSection));
    open_panel();
    QTRY_VERIFY(shown_item_named(window->contentItem(), "seasonTickAll"));
    // These names state no season, so nothing is ticked before the user does;
    // the third video has no file.
    QTRY_COMPARE(ticks(), (QList{false, false, false}));
    click(shown_item_named(window->contentItem(), "seasonTickAll"));
    QCOMPARE(ticks(), (QList{true, true, false}));
    click(shown_item_named(window->contentItem(), "seasonDownload"));
    QTRY_VERIFY(shown_item_named(window->contentItem(), "seasonDone"));
    QCOMPARE(QDir(folder).entryList({"*.en.srt"}),
             (QStringList{"Shirokuma Cafe - 01.en.srt", "Shirokuma Cafe - 02.en.srt"}));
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

    SeasonSubtitlesFlowTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_flow_season_subtitles.moc"
