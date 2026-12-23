// SPDX-License-Identifier: GPL-3.0-or-later
//
// The video speed panel's entry rules and the player page's wiring: episode
// navigation, autoplay at the end of a clip, history jumps, dropped files and
// screenshots.
//
// The page tests open a clip through VideoWindow.openVideo; playback does not
// start, so the bar is not visible, but its controls still route their signals.

#include "../viewmodels/data_root.h"
#include "services/player/mining_history.h"
#include "services/player/mining_history_store.h"
#include "services/player/playback_history.h"
#include "viewmodels/player/player_inspector_view_model.h"
#include "viewmodels/player/player_study_view_model.h"
#include "../support/quick_items.h"
#include "../support/shell_windows.h"
#include "../support/qml_test_app.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QMetaObject>
#include <QObject>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QUrl>
#include <QVariantMap>
#include <QTest>

#include <clocale>
#include <functional>
#include <memory>

namespace {

using niratan::test::item_named;

void click(QQuickItem* item) {
    QVERIFY(item != nullptr);
    QVERIFY(QMetaObject::invokeMethod(item, "clicked"));
}

std::unique_ptr<QObject> create_player_component(QQmlApplicationEngine& engine, const QString& name,
                                                 const QVariantMap& properties, QString& error) {
    const QUrl url(QStringLiteral("qrc:/qt/qml/Niratan/src/views/player/%1.qml").arg(name));
    QQmlComponent component(&engine, url);
    if (component.isError()) {
        for (const QQmlError& entry : component.errors()) {
            error += entry.toString() + QLatin1Char('\n');
        }
        return {};
    }
    std::unique_ptr<QObject> object(component.createWithInitialProperties(properties));
    if (!object) {
        for (const QQmlError& entry : component.errors()) {
            error += entry.toString() + QLatin1Char('\n');
        }
    }
    return object;
}

QQuickItem* attach(QQuickWindow& window, QObject* object) {
    auto* item = qobject_cast<QQuickItem*>(object);
    if (item == nullptr) {
        return nullptr;
    }
    item->setParentItem(window.contentItem());
    window.resize(1000, 400);
    window.show();
    return item;
}

QString touch_file(const QString& path, int size) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return {};
    }
    file.write(QByteArray(size, 'x'));
    file.close();
    return QFileInfo(path).absoluteFilePath();
}

QString make_video(const QString& base) {
    const QString source = base + QStringLiteral("/Anime");
    QDir().mkpath(source);
    return touch_file(source + QStringLiteral("/Alpha.mp4"), 10);
}

// Three episodes in one folder, in the Inspector's natural order.
QString make_episode_folder(const QString& base) {
    const QString source = base + QStringLiteral("/Episodes");
    for (const char* name : {"Show 1.mkv", "Show 2.mkv", "Show 3.mkv"}) {
        const QString path = source + QLatin1Char('/') + QString::fromLatin1(name);
        if (touch_file(path, 10).isEmpty()) {
            return {};
        }
    }
    return source;
}

QUrl episode_url(const QString& folder, const char* name) {
    return QUrl::fromLocalFile(QDir(folder).filePath(QString::fromLatin1(name)));
}

}  // namespace

class PlayerControlsTest : public QObject {
    Q_OBJECT

   private slots:
    void speed_panel_presets_and_entry();
    void episode_open_preserves_resume_history();
    void autoplay_consumes_setting_at_eof();
    void history_jump_preserves_pause();
    void page_drop_picks_the_first_media_and_subtitle();
    void screenshot_name_follows_swift();
    void failed_screenshot_discards_the_capture();
};

void PlayerControlsTest::speed_panel_presets_and_entry() {
    QQmlApplicationEngine engine;
    QString error;
    std::unique_ptr<QObject> object = create_player_component(
        engine, QStringLiteral("VideoSpeedPanel"), {{QStringLiteral("speed"), 1.5}}, error);
    QVERIFY2(object != nullptr, qPrintable(error));
    QQuickWindow window;
    QQuickItem* panel = attach(window, object.get());
    QVERIFY(panel != nullptr);

    QTRY_COMPARE(panel->property("currentLabel").toString(), QStringLiteral("1.5"));
    QStringList presets;
    QStringList texts;
    std::function<void(QQuickItem*)> collect_presets = [&](QQuickItem* item) {
        if (item->objectName() == QStringLiteral("speedPreset")) {
            presets.append(QString::number(item->property("speedValue").toDouble()));
            texts.append(item->property("text").toString());
        }
        for (QQuickItem* child : item->childItems()) {
            collect_presets(child);
        }
    };
    collect_presets(panel);
    QCOMPARE(presets,
             QStringList({QStringLiteral("0.25"), QStringLiteral("0.5"), QStringLiteral("1"),
                          QStringLiteral("1.5"), QStringLiteral("2"), QStringLiteral("3"),
                          QStringLiteral("4"), QStringLiteral("5")}));
    QCOMPARE(texts,
             QStringList({QStringLiteral("0.25×"), QStringLiteral("0.5×"), QStringLiteral("1×"),
                          QStringLiteral("1.5×"), QStringLiteral("2×"), QStringLiteral("3×"),
                          QStringLiteral("4×"), QStringLiteral("5×")}));
    QQuickItem* selected = nullptr;
    std::function<void(QQuickItem*)> find_selected = [&](QQuickItem* item) {
        if (item->objectName() == QStringLiteral("speedPreset") &&
            item->property("selected").toBool()) {
            selected = item;
        }
        for (QQuickItem* child : item->childItems()) {
            find_selected(child);
        }
    };
    find_selected(panel);
    QVERIFY2(selected != nullptr, "the current speed is not selected");
    QCOMPARE(selected->property("speedValue").toDouble(), 1.5);

    QQuickItem* slider = item_named(panel, QStringLiteral("speedSlider"));
    QVERIFY2(slider != nullptr, "the speed slider is missing");
    QCOMPARE(slider->property("from").toDouble(), 0.3);
    QCOMPARE(slider->property("to").toDouble(), 5.0);
    QCOMPARE(slider->property("stepSize").toDouble(), 0.1);

    QSignalSpy speed_spy(panel, SIGNAL(speedChangeRequested(double)));
    QQuickItem* preset_two = nullptr;
    std::function<void(QQuickItem*)> find_preset = [&](QQuickItem* item) {
        if (item->objectName() == QStringLiteral("speedPreset") &&
            item->property("speedValue").toDouble() == 2.0) {
            preset_two = item;
        }
        for (QQuickItem* child : item->childItems()) {
            find_preset(child);
        }
    };
    find_preset(panel);
    QVERIFY2(preset_two != nullptr, "the 2x preset is missing");
    QVERIFY(QMetaObject::invokeMethod(preset_two, "clicked"));
    QTRY_COMPARE(speed_spy.count(), 1);
    QCOMPARE(speed_spy.first().first().toDouble(), 2.0);
    QCOMPARE(panel->property("inputText").toString(), QStringLiteral("2"));
    panel->setProperty("inputText", QStringLiteral(" 2,4 "));
    QVERIFY(QMetaObject::invokeMethod(panel, "commitInput"));
    QTRY_COMPARE(speed_spy.count(), 2);
    QCOMPARE(speed_spy.at(1).first().toDouble(), 2.4);
    QCOMPARE(panel->property("inputText").toString(), QStringLiteral("2.4"));

    panel->setProperty("inputText", QStringLiteral("0.2"));
    QVERIFY(QMetaObject::invokeMethod(panel, "commitInput"));
    QTRY_COMPARE(speed_spy.count(), 3);
    QCOMPARE(speed_spy.at(2).first().toDouble(), 0.25);

    panel->setProperty("inputText", QStringLiteral("6"));
    QVERIFY(QMetaObject::invokeMethod(panel, "commitInput"));
    QTRY_COMPARE(speed_spy.count(), 4);
    QCOMPARE(speed_spy.at(3).first().toDouble(), 5.0);

    // A non-number resets the field to the current label and sets nothing.
    panel->setProperty("inputText", QStringLiteral("fast"));
    QVERIFY(QMetaObject::invokeMethod(panel, "commitInput"));
    QCOMPARE(speed_spy.count(), 4);
    QCOMPARE(panel->property("inputText").toString(), QStringLiteral("1.5"));
}

namespace {

QQuickItem* open_video_in_window(QQmlApplicationEngine& engine, const QString& video,
                                 QQuickWindow** video_window) {
    engine.loadFromModule(QStringLiteral("Niratan"), QStringLiteral("MainWindow"));
    if (engine.rootObjects().isEmpty()) {
        return nullptr;
    }
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst());
    if (window == nullptr) {
        return nullptr;
    }
    if (!QTest::qWaitForWindowExposed(window)) {
        return nullptr;
    }
    *video_window = niratan::test::shell_window(window, QStringLiteral("videoWindow"));
    if (*video_window == nullptr) {
        return nullptr;
    }
    // The window hands the open request to PlayerPage.
    if (!QMetaObject::invokeMethod(
            *video_window, "openVideo", Q_ARG(QVariant, QVariant(QUrl::fromLocalFile(video))),
            Q_ARG(QVariant, QVariant(QUrl())), Q_ARG(QVariant, QVariant(false)))) {
        return nullptr;
    }
    QQuickItem* player = nullptr;
    if (!QTest::qWaitForWindowExposed(*video_window)) {
        return nullptr;
    }
    player = (*video_window)->findChild<QQuickItem*>(QStringLiteral("videoPlayerPage"));
    return player;
}

}  // namespace

// The ordinary episode open keeps Show 3's stored 12.0 s resumable state
// instead of starting from the beginning. The pending restore position is
// consumed after loading, so the store is the check.
void PlayerControlsTest::episode_open_preserves_resume_history() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const QString folder = make_episode_folder(root.path());
    QVERIFY(!folder.isEmpty());
    const QUrl third = episode_url(folder, "Show 3.mkv");

    niratan::player::PlaybackHistory history = niratan::player::PlaybackHistory::at_data_root();
    QVERIFY(history.save(third.toLocalFile(), 12.0, 100.0));
    QCOMPARE(history.resume_position(third.toLocalFile()).value_or(-1.0), 12.0);

    QQmlApplicationEngine engine;
    QQuickWindow* video_window = nullptr;
    QQuickItem* player = open_video_in_window(
        engine, episode_url(folder, "Show 2.mkv").toLocalFile(), &video_window);
    QVERIFY2(player != nullptr, "the Video window did not open the player");
    auto* inspector = player->findChild<niratan::viewmodels::PlayerInspectorViewModel*>(
        QStringLiteral("inspectorModel"));
    QVERIFY(inspector != nullptr);
    QTRY_VERIFY(inspector->can_play_next_episode());
    QQuickItem* mpv = item_named(video_window->contentItem(), QStringLiteral("mpvItem"));
    QVERIFY(mpv != nullptr);
    QVERIFY(mpv->property("videoSettings").toMap().value("videoRememberPlaybackPosition").toBool());

    QSignalSpy spy(inspector, &niratan::viewmodels::PlayerInspectorViewModel::episodeRequested);
    QQuickItem* bar = item_named(player, QStringLiteral("videoControlBar"));
    QVERIFY(bar != nullptr);
    click(item_named(bar, QStringLiteral("nextButton")));
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toUrl(), third);
    QTRY_COMPARE(player->property("videoFile").toUrl(), third);

    const auto state = history.state(third.toLocalFile());
    QVERIFY(state.has_value());
    QCOMPARE(state->position, 12.0);
    QVERIFY(state->resumable());
}

// EOF reads videoAutoPlayNext each time; a change applies without
// reopening, the final episode opens nothing, and manual transport ignores it.
void PlayerControlsTest::autoplay_consumes_setting_at_eof() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const QString folder = make_episode_folder(root.path());
    QVERIFY(!folder.isEmpty());

    QQmlApplicationEngine engine;
    QQuickWindow* video_window = nullptr;
    QQuickItem* player = open_video_in_window(
        engine, episode_url(folder, "Show 2.mkv").toLocalFile(), &video_window);
    QVERIFY2(player != nullptr, "the Video window did not open the player");
    auto* inspector = player->findChild<niratan::viewmodels::PlayerInspectorViewModel*>(
        QStringLiteral("inspectorModel"));
    QVERIFY(inspector != nullptr);
    QTRY_VERIFY(inspector->can_play_next_episode());
    QSignalSpy spy(inspector, &niratan::viewmodels::PlayerInspectorViewModel::episodeRequested);

    QQuickItem* mpv = item_named(video_window->contentItem(), QStringLiteral("mpvItem"));
    QVERIFY(mpv != nullptr);
    QVERIFY(mpv->property("videoSettings").toMap().value("videoAutoPlayNext").toBool());

    bool stored = false;
    QVERIFY(QMetaObject::invokeMethod(mpv, "changeVideoSetting", Q_RETURN_ARG(bool, stored),
                                      Q_ARG(QString, QStringLiteral("videoAutoPlayNext")),
                                      Q_ARG(QVariant, QVariant(false))));
    QVERIFY(stored);
    QVERIFY(QMetaObject::invokeMethod(mpv, "ended"));
    QCOMPARE(spy.count(), 0);

    QVERIFY(QMetaObject::invokeMethod(mpv, "changeVideoSetting", Q_RETURN_ARG(bool, stored),
                                      Q_ARG(QString, QStringLiteral("videoAutoPlayNext")),
                                      Q_ARG(QVariant, QVariant(true))));
    QVERIFY(stored);
    QVERIFY(QMetaObject::invokeMethod(mpv, "ended"));
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toUrl(), episode_url(folder, "Show 3.mkv"));
    QTRY_COMPARE(player->property("videoFile").toUrl(), episode_url(folder, "Show 3.mkv"));

    // Last episode: autoplay has no next neighbor to open.
    QVERIFY(QMetaObject::invokeMethod(mpv, "ended"));
    QCOMPARE(spy.count(), 1);

    // Manual transport still navigates while autoplay is off.
    QVERIFY(QMetaObject::invokeMethod(mpv, "changeVideoSetting", Q_RETURN_ARG(bool, stored),
                                      Q_ARG(QString, QStringLiteral("videoAutoPlayNext")),
                                      Q_ARG(QVariant, QVariant(false))));
    QVERIFY(stored);
    QQuickItem* bar = item_named(player, QStringLiteral("videoControlBar"));
    QVERIFY(bar != nullptr);
    QQuickItem* previous = item_named(bar, QStringLiteral("previousButton"));
    QVERIFY(previous != nullptr);
    QTRY_VERIFY(previous->property("enabled").toBool());
    click(previous);
    QCOMPARE(spy.count(), 2);
    QCOMPARE(spy.at(1).at(0).toUrl(), episode_url(folder, "Show 2.mkv"));
}

// PlayerPage captures the play state before a jump and restores it after
// the resolved seek, including when the jump opens another video.
void PlayerControlsTest::history_jump_preserves_pause() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const QString video = make_video(root.path());
    const QString other = touch_file(root.path() + QStringLiteral("/Anime/Beta.mp4"), 10);
    QVERIFY(!other.isEmpty());

    auto store = niratan::player::MiningHistoryStore::at_data_root();
    QVERIFY(store.clear());
    const auto record = [](const char* id, double created_at, const QString& file_name,
                           const QString& path, double cue_start) {
        niratan::player::MiningHistoryItem item;
        item.id = id;
        item.created_at = created_at;
        item.subtitle_text = "cue";
        item.video_file_name = file_name.toStdString();
        item.video_title = item.video_file_name;
        item.subtitle_source_name = item.video_file_name;
        if (!path.isEmpty()) {
            item.video_path = path.toStdString();
        }
        item.cue_start = cue_start;
        item.cue_end = cue_start + 1.0;
        return item;
    };
    QVERIFY(store.add(record("same", 100.0, QFileInfo(video).fileName(), QString(), 12.5), 25));
    QVERIFY(store.add(record("other", 200.0, QFileInfo(other).fileName(),
                             QFileInfo(other).canonicalFilePath(), 3.0),
                      25));

    QQmlApplicationEngine engine;
    QQuickWindow* video_window = nullptr;
    QQuickItem* player = open_video_in_window(engine, video, &video_window);
    QVERIFY(player != nullptr);
    auto* study = player->findChild<niratan::viewmodels::PlayerStudyViewModel*>();
    QVERIFY(study != nullptr);
    study->refreshHistory();
    study->setVideo(QUrl::fromLocalFile(video));
    study->setPlaybackReady(true);
    study->updatePlayback(0.0, 0.0);
    QQuickItem* mpv = item_named(video_window->contentItem(), QStringLiteral("mpvItem"));
    QVERIFY(mpv != nullptr);
    QSignalSpy requests(study,
                        &niratan::viewmodels::PlayerStudyViewModel::historySubtitleRequested);

    // A jump inside the current video while paused stays paused after its seek.
    mpv->setProperty("paused", true);
    QVERIFY(QMetaObject::invokeMethod(player, "jumpToHistory",
                                      Q_ARG(QVariant, QVariant(QStringLiteral("same")))));
    QCOMPARE(requests.size(), 1);
    QVERIFY(mpv->property("paused").toBool());

    // A jump to another video captures the state before the open and restores
    // it after the new video's resolved seek.
    requests.clear();
    mpv->setProperty("paused", true);
    QVERIFY(QMetaObject::invokeMethod(player, "jumpToHistory",
                                      Q_ARG(QVariant, QVariant(QStringLiteral("other")))));
    QCOMPARE(player->property("historyJumpWasPlaying").toBool(), false);
    QCOMPARE(requests.size(), 0);
    study->setPlaybackReady(true);
    QCOMPARE(requests.size(), 1);
    QVERIFY(mpv->property("paused").toBool());
}

// The first media file wins and binds the first subtitle; a subtitle
// alone loads into the open video; other and remote files do nothing.
void PlayerControlsTest::page_drop_picks_the_first_media_and_subtitle() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const QString video = make_video(root.path());
    const QString folder = QFileInfo(video).absolutePath();
    const QString other_video = touch_file(folder + QStringLiteral("/Beta.MKV"), 10);
    const QString subtitle = touch_file(folder + QStringLiteral("/Episode.SRT"), 10);
    const QString other = touch_file(folder + QStringLiteral("/notes.txt"), 10);
    QVERIFY(!other_video.isEmpty() && !subtitle.isEmpty() && !other.isEmpty());

    QQmlApplicationEngine engine;
    QQuickWindow* video_window = nullptr;
    QQuickItem* player = open_video_in_window(engine, video, &video_window);
    QVERIFY2(player != nullptr, "the Video window did not open the player");

    const QVariantList drop{QVariant(QUrl::fromLocalFile(subtitle)),
                            QVariant(QUrl::fromLocalFile(other)),
                            QVariant(QUrl::fromLocalFile(other_video))};
    QVERIFY(
        QMetaObject::invokeMethod(player, "handleDroppedUrls", Q_ARG(QVariant, QVariant(drop))));
    QTRY_COMPARE(player->property("videoFile").toUrl(), QUrl::fromLocalFile(other_video));
    QTRY_COMPARE(player->property("pendingSubtitleUrl").toUrl(), QUrl::fromLocalFile(subtitle));

    // A subtitle alone stays on the current video instead of opening media.
    const QVariantList subtitle_only{QVariant(QUrl::fromLocalFile(subtitle))};
    QVERIFY(QMetaObject::invokeMethod(player, "handleDroppedUrls",
                                      Q_ARG(QVariant, QVariant(subtitle_only))));
    QCOMPARE(player->property("videoFile").toUrl(), QUrl::fromLocalFile(other_video));

    // An unrelated file leaves the page alone.
    const QVariantList unrelated{QVariant(QUrl::fromLocalFile(other))};
    QVERIFY(QMetaObject::invokeMethod(player, "handleDroppedUrls",
                                      Q_ARG(QVariant, QVariant(unrelated))));
    QCOMPARE(player->property("videoFile").toUrl(), QUrl::fromLocalFile(other_video));

    // A remote URL is not a dropped file.
    const QVariantList remote{
        QVariant(QUrl(QStringLiteral("https://example.com/Episode%2001.mp4")))};
    QVERIFY(
        QMetaObject::invokeMethod(player, "handleDroppedUrls", Q_ARG(QVariant, QVariant(remote))));
    QCOMPARE(player->property("videoFile").toUrl(), QUrl::fromLocalFile(other_video));

    // With no video open a dropped subtitle does nothing.
    QVERIFY(QMetaObject::invokeMethod(player, "unloadVideo"));
    QCOMPARE(player->property("videoFile").toUrl(), QUrl());
    QVERIFY(QMetaObject::invokeMethod(player, "handleDroppedUrls",
                                      Q_ARG(QVariant, QVariant(subtitle_only))));
    QCOMPARE(player->property("videoFile").toUrl(), QUrl());
}

// The save panel's default file name is the video stem with ":" replaced
// by "-", then the current seconds with three decimals.
void PlayerControlsTest::screenshot_name_follows_swift() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const QString video = make_video(root.path());

    QQmlApplicationEngine engine;
    QQuickWindow* video_window = nullptr;
    QQuickItem* player = open_video_in_window(engine, video, &video_window);
    QVERIFY2(player != nullptr, "the Video window did not open the player");

    QVariant name;
    QVERIFY(QMetaObject::invokeMethod(player, "screenshotFileName", Q_RETURN_ARG(QVariant, name),
                                      Q_ARG(QVariant, 65.5)));
    QCOMPARE(name.toString(), QStringLiteral("Alpha-65.500.png"));
    QVERIFY(QMetaObject::invokeMethod(player, "screenshotFileName", Q_RETURN_ARG(QVariant, name),
                                      Q_ARG(QVariant, 12.3456)));
    QCOMPARE(name.toString(), QStringLiteral("Alpha-12.346.png"));

    player->setProperty("videoFile",
                        QUrl::fromLocalFile(QFileInfo(video).absolutePath() +
                                            QStringLiteral("/Alpha: Part 2.mkv")));
    QVERIFY(QMetaObject::invokeMethod(player, "screenshotFileName", Q_RETURN_ARG(QVariant, name),
                                      Q_ARG(QVariant, 0.0)));
    QCOMPARE(name.toString(), QStringLiteral("Alpha- Part 2-0.000.png"));

    QObject* dialog = video_window->findChild<QObject*>(QStringLiteral("screenshotFileDialog"));
    QVERIFY2(dialog != nullptr, "the screenshot save panel is missing");
    QCOMPARE(dialog->property("fileMode").toInt(), 2);
    QCOMPARE(dialog->property("defaultSuffix").toString(), QStringLiteral("png"));
    QVERIFY(!player->property("canSaveScreenshot").toBool());
}

// A write that cannot reach the destination still discards the temporary
// capture, so a failed save leaves no stray file.
void PlayerControlsTest::failed_screenshot_discards_the_capture() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const QString video = make_video(root.path());

    QQmlApplicationEngine engine;
    QQuickWindow* video_window = nullptr;
    QQuickItem* player = open_video_in_window(engine, video, &video_window);
    QVERIFY2(player != nullptr, "the Video window did not open the player");

    QObject* controller = video_window->findChild<QObject*>(QStringLiteral("playerScreenshot"));
    QVERIFY2(controller != nullptr, "the screenshot controller is missing");
    const QString capture = touch_file(root.path() + QStringLiteral("/capture.png"), 16);
    QVERIFY(!capture.isEmpty());
    QVERIFY(controller->setProperty("pendingCapture", QUrl::fromLocalFile(capture)));
    QSignalSpy failed_spy(controller, SIGNAL(failed()));

    const QString missing = QFileInfo(capture).absolutePath() + QStringLiteral("/missing/out.png");
    QVERIFY(!QFileInfo(QFileInfo(missing).absolutePath()).exists());
    QVERIFY(QMetaObject::invokeMethod(controller, "write",
                                      Q_ARG(QVariant, QVariant(QUrl::fromLocalFile(missing)))));
    QCOMPARE(failed_spy.count(), 1);
    QVERIFY2(!QFile::exists(capture), "the failed save leaked the temporary capture");
    QVERIFY(!QFile::exists(missing));
    QVERIFY(controller->property("pendingCapture").toUrl().isEmpty());
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    niratan::test::configure_qml_test_app();

    PlayerControlsTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_player_controls.moc"
