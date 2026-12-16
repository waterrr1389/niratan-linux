// SPDX-License-Identifier: GPL-3.0-or-later
//
// Shared setup for the Video window tests: a video library with two clips, a
// bound subtitle, saved playback positions and cached posters inside the
// test's data root, and helpers that load MainWindow, find a library card and
// wait for the Video window the shell creates after its first frame. The
// setup helpers check each step with the test's own assertions; a test calls
// them through NIRATAN_SETUP so a failed step ends it.

#pragma once

#include "data_root.h"
#include "setup_step.h"

#include "services/player/playback_history.h"
#include "services/storage/app_paths.h"
#include "services/video/library_catalog.h"
#include "services/video/thumbnail_store.h"

#include <QBuffer>
#include <QColor>
#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QMetaObject>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QString>
#include <QTest>
#include <QUrl>

#include <filesystem>
#include <system_error>

namespace niratan::test {

inline void collect_named(QQuickItem* item, const QString& name, QList<QQuickItem*>& found) {
    if (item->objectName() == name) {
        found.append(item);
    }
    for (QQuickItem* child : item->childItems()) {
        collect_named(child, name, found);
    }
}

inline QQuickItem* card_with_id(QQuickItem* root, const QString& id) {
    QList<QQuickItem*> found;
    collect_named(root, QStringLiteral("videoCard"), found);
    for (QQuickItem* card : found) {
        if (card->property("rowID").toString() == id) {
            return card;
        }
    }
    return nullptr;
}

inline void click(QQuickItem* item) {
    QVERIFY(item != nullptr);
    QVERIFY(QMetaObject::invokeMethod(item, "clicked"));
}

inline QString touch_file(const QString& path, int size) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return {};
    }
    file.write(QByteArray(size, 'x'));
    file.close();
    return QFileInfo(path).absoluteFilePath();
}

inline void seed_thumbnail_cache() {
    const auto directory = niratan::video::default_thumbnail_cache_directory();
    if (directory.empty()) {
        return;
    }
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error) {
        return;
    }
    QImage image(16, 9, QImage::Format_RGB32);
    image.fill(QColor(52, 96, 132));
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    const QByteArray bytes = buffer.data();

    niratan::video::LibraryStore store;
    for (const auto& item : store.catalog().items) {
        const auto request = niratan::video::ThumbnailRequest::for_item(item);
        const auto file =
            directory / (niratan::video::thumbnail_cache_key(request).toStdString() + ".png");
        QFile output(QString::fromStdString(file.string()));
        if (output.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            output.write(bytes);
        }
    }
}

struct VideoFixture {
    QString source;
    QString alpha;
    QString beta;
    QString subtitle;
};

inline VideoFixture make_video_fixture(const QString& base) {
    VideoFixture fixture;
    fixture.source = base + QStringLiteral("/Anime");
    QDir().mkpath(fixture.source);
    fixture.alpha = touch_file(fixture.source + QStringLiteral("/Alpha.mp4"), 10);
    fixture.beta = touch_file(fixture.source + QStringLiteral("/Beta.mkv"), 30);
    fixture.subtitle = touch_file(fixture.source + QStringLiteral("/Alpha.ja.srt"), 4);

    const auto root = niratan::storage::data_root();
    niratan::video::LibraryStore store(root / "video_library.json");
    const auto source = store.add_source(std::filesystem::path(fixture.source.toStdString()));
    store.scan_source(source.id);
    store.bind_subtitle(fixture.alpha, fixture.subtitle);
    niratan::player::PlaybackHistory history(root / "video_playback_history.json");
    history.save(fixture.alpha, 20, 100);
    history.save(fixture.beta, 50, 100);
    seed_thumbnail_cache();
    return fixture;
}

inline QQuickWindow* load_main_window(QQmlApplicationEngine& engine) {
    engine.loadFromModule(QStringLiteral("Niratan"), QStringLiteral("MainWindow"));
    if (engine.rootObjects().isEmpty()) {
        return nullptr;
    }
    return qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst());
}

// The Video window, which the shell creates after its first frame.
inline QQuickWindow* warmed_video_window(QQuickWindow* main) {
    QQuickWindow* video = nullptr;
    const bool created = QTest::qWaitFor(
        [&] {
            video = main->findChild<QQuickWindow*>(QStringLiteral("videoWindow"));
            return video != nullptr;
        },
        QDeadlineTimer(20000));
    return created ? video : nullptr;
}

// Opens a clip from the Video library of a shown main window and returns the
// exposed Video window, or null when any step times out.
inline QQuickWindow* open_clip(QQuickWindow* main, const QString& clip) {
    main->setProperty("sectionIndex", 2);
    QQuickItem* card = nullptr;
    if (!QTest::qWaitFor(
            [&] { return (card = card_with_id(main->contentItem(), clip)) != nullptr; })) {
        return nullptr;
    }
    auto* video = warmed_video_window(main);
    if (video == nullptr || !QMetaObject::invokeMethod(card, "clicked") ||
        !QTest::qWaitFor([&] { return video->isVisible(); }) ||
        !QTest::qWaitForWindowExposed(video)) {
        return nullptr;
    }
    return video;
}

// MainWindow loaded and exposed.
inline void show_main_window(QQmlApplicationEngine& engine, QQuickWindow*& window) {
    window = load_main_window(engine);
    QVERIFY(window != nullptr);
    QVERIFY(QTest::qWaitForWindowExposed(window));
}

// The library card of `clip` in the shown Video section.
inline void wait_for_card(QQuickWindow* window, const QString& clip, QQuickItem*& card) {
    QTRY_VERIFY((card = card_with_id(window->contentItem(), clip)) != nullptr);
}

// Clicks a library card and waits until the warmed Video window shows.
inline void open_card(QQuickWindow* window, QQuickItem* card, QQuickWindow*& video) {
    video = warmed_video_window(window);
    QVERIFY(video != nullptr);
    click(card);
    QTRY_VERIFY(video->isVisible());
}

// The player page inside the Video window.
inline void wait_for_player(QQuickWindow* video, QQuickItem*& player) {
    QTRY_VERIFY((player = video->findChild<QQuickItem*>(QStringLiteral("videoPlayerPage"))) !=
                nullptr);
}

// A Video window loaded on its own, not yet shown.
inline void load_video_window(QQmlApplicationEngine& engine, QQuickWindow*& video) {
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/shell/VideoWindow.qml")));
    video = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));
    QVERIFY(video != nullptr);
}

}  // namespace niratan::test
