// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Video settings page's live reload chain from an open Settings page to
// an open PlayerPage.
//
// Runs offscreen with a fresh data root, because the case writes
// settings.json.

#include "../viewmodels/data_root.h"
#include "settings_form_fixture.h"
#include "services/player/mining_history.h"
#include "services/player/mining_history_store.h"
#include "services/storage/app_paths.h"
#include "services/storage/json_file.h"
#include "viewmodels/player/player_study_view_model.h"
#include "../support/quick_items.h"
#include "../support/qml_test_app.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonObject>
#include <QMetaObject>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSize>
#include <QUrl>
#include <QVariantMap>
#include <QTest>

#include <clocale>
#include <memory>

namespace {

QQuickItem* find_item(QQuickItem* root, const QString& name) {
    return niratan::test::item_named(root, name);
}

QJsonObject stored_settings() {
    const auto read =
        niratan::storage::read_json_file(niratan::storage::data_root() / "settings.json");
    return read.document.object();
}

void click(QQuickItem* item) {
    QVERIFY(item != nullptr);
    QVERIFY(QMetaObject::invokeMethod(item, "clicked"));
}

std::unique_ptr<QObject> create_main_window(QQmlApplicationEngine& engine, int height,
                                            QQuickWindow*& window) {
    return niratan::test::create_main_window(engine, 1, QSize(1000, height), window);
}

QString touch_video(const QString& root) {
    QDir().mkpath(root + QStringLiteral("/video"));
    const QString path = root + QStringLiteral("/video/Alpha.mp4");
    QFile file(path);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QByteArrayLiteral("fake"));
        file.close();
    }
    return QFileInfo(path).absoluteFilePath();
}

}  // namespace

class SettingsVideoTest : public QObject {
    Q_OBJECT

   private slots:
    void video_edits_reach_an_open_player();
};

// An edit on the open Settings page reaches an open player without
// reopening the video. The mining limit moves in steps of 25, but the steps down
// to 0, which clears the saved records, stay single.
void SettingsVideoTest::video_edits_reach_an_open_player() {
    niratan::test::TempDataRoot data;
    QVERIFY(data.isValid());
    const QString video = touch_video(data.path());

    auto store = niratan::player::MiningHistoryStore::at_data_root();
    QVERIFY(store.clear());
    niratan::player::MiningHistoryItem item;
    item.id = "saved";
    item.created_at = 100.0;
    item.subtitle_text = "saved cue";
    item.video_file_name = "Alpha.mp4";
    item.video_title = "Alpha.mp4";
    item.subtitle_source_name = "Alpha.mp4";
    item.cue_start = 1.0;
    item.cue_end = 2.0;
    QVERIFY(store.add(item, 25));

    QQmlApplicationEngine engine;
    QQuickWindow* window = nullptr;
    std::unique_ptr<QObject> object = create_main_window(engine, 800, window);
    QVERIFY2(object != nullptr, "MainWindow was not created");
    // The shell creates the Video window after its first frame.
    QQuickWindow* video_window = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT(
        (video_window = window->findChild<QQuickWindow*>(QStringLiteral("videoWindow"))) != nullptr,
        20000);
    QVERIFY(QMetaObject::invokeMethod(
        video_window, "openVideo", Q_ARG(QVariant, QVariant(QUrl::fromLocalFile(video))),
        Q_ARG(QVariant, QVariant(QUrl())), Q_ARG(QVariant, QVariant(false))));
    QQuickItem* player = nullptr;
    QTRY_VERIFY((player = video_window->findChild<QQuickItem*>(
                     QStringLiteral("videoPlayerPage"))) != nullptr);
    QQuickItem* mpv = nullptr;
    QTRY_VERIFY((mpv = find_item(video_window->contentItem(), QStringLiteral("mpvItem"))) !=
                nullptr);
    auto* study = player->findChild<niratan::viewmodels::PlayerStudyViewModel*>();
    QVERIFY(study != nullptr);
    QCOMPARE(study->history().size(), 1);

    window->setProperty("sectionIndex", 4);
    QTRY_VERIFY(find_item(window->contentItem(), QStringLiteral("settingsRow-video")) != nullptr);
    click(find_item(window->contentItem(), QStringLiteral("settingsRow-video")));
    QQuickItem* form = nullptr;
    QTRY_VERIFY((form = find_item(window->contentItem(), QStringLiteral("settings-video"))) !=
                nullptr);
    QQuickItem* limit = nullptr;
    QTRY_VERIFY((limit = find_item(form, QStringLiteral("videoMiningLimit"))) != nullptr);

    auto* stepper = limit->property("trailingItem").value<QQuickItem*>();
    QVERIFY(stepper != nullptr);
    window->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(window));
    stepper->forceActiveFocus();
    const auto stored_limit = [] {
        return stored_settings().value(QStringLiteral("videoMiningHistoryLimit")).toInt();
    };
    QTest::keyClick(window, Qt::Key_Up);
    QCOMPARE(stored_limit(), 50);
    QTest::keyClick(window, Qt::Key_Down);
    QCOMPARE(stored_limit(), 25);
    QTest::keyClick(window, Qt::Key_Down);
    QCOMPARE(stored_limit(), 24);
    QCOMPARE(niratan::player::MiningHistoryStore::at_data_root().load_snapshot().items.size(),
             std::size_t(1));
    for (int step = 0; step < 24; ++step) {
        QTest::keyClick(window, Qt::Key_Down);
    }
    QTRY_COMPARE(stored_settings().value(QStringLiteral("videoMiningHistoryLimit")).toInt(), 0);
    QTRY_COMPARE(mpv->property("videoSettings")
                     .toMap()
                     .value(QStringLiteral("videoMiningHistoryLimit"))
                     .toInt(),
                 0);
    QTRY_VERIFY(niratan::player::MiningHistoryStore::at_data_root().load_snapshot().items.empty());
    QTRY_COMPARE(study->history_limit(), 0);
    QVERIFY(study->history().isEmpty());

    QQuickItem* layout = find_item(form, QStringLiteral("videoControlBarLayout"));
    QVERIFY(layout);
    QVERIFY(QMetaObject::invokeMethod(layout, "activated", Q_ARG(int, 1)));
    QTRY_COMPARE(mpv->property("videoSettings")
                     .toMap()
                     .value(QStringLiteral("videoControlBarLayout"))
                     .toString(),
                 QStringLiteral("compactBottom"));
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    niratan::test::configure_qml_test_app();

    SettingsVideoTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_settings_video.moc"
