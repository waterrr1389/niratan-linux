// SPDX-License-Identifier: GPL-3.0-or-later
//
// The video library page's collection wiring. The data root is a temporary
// directory with two generated videos, one bound subtitle, one saved playback
// position and one collection, so no test reads the user's library.

#include "../viewmodels/data_root.h"

#include "services/player/playback_history.h"
#include "services/storage/app_paths.h"
#include "services/video/library_catalog.h"
#include "services/video/thumbnail_store.h"
#include "../support/click_ready.h"
#include "../support/quick_items.h"
#include "../support/qml_messages.h"
#include "../support/qml_test_app.h"

#include <QBuffer>
#include <QColor>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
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
#include <QTest>

#include <clocale>
#include <filesystem>
#include <memory>

namespace {

using niratan::test::collect_qml_messages;
using niratan::test::error_text;
using niratan::test::g_previous_handler;
using niratan::test::visual_texts;

using niratan::test::items_named;
using niratan::test::shown;
using niratan::test::shown_item_named;

QQuickItem* shown_control(QQuickItem* item, const char* type, const QString& text) {
    if (item->inherits(type) && item->property("text").toString() == text && shown(item)) {
        return item;
    }
    for (QQuickItem* child : item->childItems()) {
        if (QQuickItem* found = shown_control(child, type, text)) {
            return found;
        }
    }
    return nullptr;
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

QByteArray thumbnail_png_bytes() {
    QImage image(16, 9, QImage::Format_RGB32);
    image.fill(QColor(52, 96, 132));
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return buffer.data();
}

// Every library fixture seeds one small valid PNG per video so no view
// test starts a real thumbnail generator.
void seed_thumbnail_cache() {
    const auto directory = niratan::video::default_thumbnail_cache_directory();
    if (directory.empty()) {
        return;
    }
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error) {
        return;
    }
    niratan::video::LibraryStore store;
    for (const auto& item : store.catalog().items) {
        const auto request = niratan::video::ThumbnailRequest::for_item(item);
        const auto file =
            directory / (niratan::video::thumbnail_cache_key(request).toStdString() + ".png");
        QFile output(QString::fromStdString(file.string()));
        if (output.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            output.write(thumbnail_png_bytes());
        }
    }
}

struct Fixture {
    QString source;
    QString alpha;
    QString beta;
    QString subtitle;
};

Fixture make_fixture(const QString& base) {
    Fixture fixture;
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
    store.create_collection(QStringLiteral("Arc"), {fixture.beta});

    niratan::player::PlaybackHistory history(root / "video_playback_history.json");
    history.save(fixture.alpha, 20, 100);
    seed_thumbnail_cache();
    return fixture;
}

void click(QQuickItem* item) {
    QVERIFY(item != nullptr);
    QVERIFY(QMetaObject::invokeMethod(item, "clicked"));
}

void trigger_menu_item(QQuickItem* menu_item) {
    QVERIFY(menu_item != nullptr);
    QVERIFY(QMetaObject::invokeMethod(menu_item, "triggered"));
}

QQuickItem* card_with_id(QQuickItem* page, const QString& id) {
    for (QQuickItem* card : items_named(page, QStringLiteral("videoCard"))) {
        if (card->property("rowID").toString() == id) {
            return card;
        }
    }
    return nullptr;
}

QObject* find_model(QQuickItem* page) {
    return page->findChild<QObject*>(QStringLiteral("videoLibraryModel"));
}

}  // namespace

class VideoLibraryViewTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void delete_collection_asks_then_removes_only_the_collection();
    void remove_folder_asks_then_keeps_the_files();

   private:
    std::unique_ptr<QObject> create_page(QQuickWindow& window, const QSize& size, QString& error);

    QQmlApplicationEngine engine_;
};

void VideoLibraryViewTest::initTestCase() {
    g_previous_handler = qInstallMessageHandler(collect_qml_messages);
}

std::unique_ptr<QObject> VideoLibraryViewTest::create_page(QQuickWindow& window, const QSize& size,
                                                           QString& error) {
    window.resize(size);
    window.show();
    if (!QTest::qWaitForWindowExposed(&window)) {
        error = QStringLiteral("the test window was not exposed");
        return {};
    }
    window.requestActivate();
    if (!QTest::qWaitForWindowActive(&window)) {
        error = QStringLiteral("the test window was not activated");
        return {};
    }

    const QUrl url(QStringLiteral("qrc:/qt/qml/Niratan/src/views/pages/VideoLibraryPage.qml"));
    QQmlComponent component(&engine_, url);
    if (component.isError()) {
        error = QStringLiteral("VideoLibraryPage: ") + error_text(component);
        return {};
    }

    std::unique_ptr<QObject> object(component.beginCreate(engine_.rootContext()));
    if (!object) {
        error = QStringLiteral("VideoLibraryPage: ") + error_text(component);
        return {};
    }

    auto* item = qobject_cast<QQuickItem*>(object.get());
    if (item == nullptr) {
        error = QStringLiteral("VideoLibraryPage is not an Item");
        return {};
    }
    item->setParentItem(window.contentItem());
    item->setWidth(size.width());
    item->setHeight(size.height());
    component.completeCreate();
    return object;
}

// The section menu asks, then removes the collection while its videos
// stay in the library.
void VideoLibraryViewTest::delete_collection_asks_then_removes_only_the_collection() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const Fixture fixture = make_fixture(root.path());

    QQuickWindow window;
    QString error;
    std::unique_ptr<QObject> object = create_page(window, QSize(960, 640), error);
    QVERIFY2(object != nullptr, qPrintable(error));
    auto* page = qobject_cast<QQuickItem*>(object.get());
    QVERIFY(page != nullptr);
    QObject* model = find_model(page);
    QVERIFY(model != nullptr);

    QQuickItem* collections = shown_item_named(page, QStringLiteral("modeRow-collections"));
    QVERIFY(collections != nullptr);
    click(collections);
    QTRY_VERIFY(visual_texts(page).contains(QStringLiteral("Arc")));

    QQuickItem* actions = nullptr;
    QTRY_VERIFY((actions = shown_item_named(page, QStringLiteral("collectionActionsButton"))) !=
                nullptr);
    click(actions);
    QQuickItem* delete_item = nullptr;
    QTRY_VERIFY((delete_item = shown_control(window.contentItem(), "QQuickMenuItem",
                                             QStringLiteral("Delete Collection"))) != nullptr);
    trigger_menu_item(delete_item);

    auto* dialog = page->findChild<QObject*>(QStringLiteral("deleteCollectionDialog"));
    QVERIFY2(dialog != nullptr, "the Delete Collection confirmation is missing");
    QTRY_VERIFY(dialog->property("visible").toBool());
    QCOMPARE(dialog->property("title").toString(), QStringLiteral("Delete Collection?"));
    QVERIFY2(visual_texts(window.contentItem())
                 .contains(QStringLiteral(
                     "This removes the collection but keeps its videos in your library.")),
             "the confirmation message is missing");
    QQuickItem* confirm = nullptr;
    QQuickItem* cancel = nullptr;
    QTRY_VERIFY(dialog->property("opened").toBool());
    QVERIFY2((confirm = shown_control(window.contentItem(), "QQuickAbstractButton",
                                      QStringLiteral("Delete Collection"))) != nullptr,
             "the confirmation has no destructive button");
    QVERIFY2((cancel = shown_control(window.contentItem(), "QQuickAbstractButton",
                                     QStringLiteral("Cancel"))) != nullptr,
             "the confirmation has no Cancel button");

    // Enter does not delete, and cancels once the keyboard is on Cancel.
    QSignalSpy accepted(dialog, SIGNAL(accepted()));
    confirm->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(&window, Qt::Key_Return);
    QVERIFY(dialog->property("opened").toBool());
    cancel->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(&window, Qt::Key_Return);
    QTRY_VERIFY(!dialog->property("visible").toBool());
    QCOMPARE(accepted.count(), 0);
    QVERIFY(QMetaObject::invokeMethod(dialog, "open"));
    QTRY_VERIFY(dialog->property("opened").toBool());

    // The first answer counts: a click while the alert fades out is no second.
    const auto press = [&window](QQuickItem* button) {
        const QPointF centre = button->mapToScene(button->boundingRect().center());
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, centre.toPoint());
    };
    press(cancel);
    QVERIFY(dialog->property("visible").toBool());
    press(confirm);
    QTRY_VERIFY(!dialog->property("visible").toBool());
    QCOMPARE(accepted.count(), 0);
    QVERIFY(QMetaObject::invokeMethod(dialog, "open"));
    QTRY_VERIFY(dialog->property("opened").toBool());
    press(confirm);
    press(confirm);
    QCOMPARE(accepted.count(), 1);

    QTRY_COMPARE(model->property("modeCounts").toMap().value("collections").toInt(), 0);
    QVERIFY2(model->property("sections").toList().isEmpty(),
             "the collection section survives its deletion");

    model->setProperty("displayMode", QStringLiteral("all"));
    QTRY_VERIFY(card_with_id(page, fixture.beta) != nullptr);
    // Without collections every video would need review.
    QTRY_VERIFY(shown_item_named(page, QStringLiteral("modeRow-collections")) == nullptr);
    QVERIFY(shown_item_named(page, QStringLiteral("modeRow-needsReview")) == nullptr);
}

// A right click on a folder offers what its button does. The question names the
// folder and says the files stay. The lists nothing can fill are not offered.
void VideoLibraryViewTest::remove_folder_asks_then_keeps_the_files() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const Fixture fixture = make_fixture(root.path());

    QQuickWindow window;
    QString error;
    std::unique_ptr<QObject> object = create_page(window, QSize(960, 640), error);
    QVERIFY2(object != nullptr, qPrintable(error));
    auto* page = qobject_cast<QQuickItem*>(object.get());
    QVERIFY(page != nullptr);
    QObject* model = find_model(page);
    QVERIFY(model != nullptr);
    // The fixture has a stored collection and no favourite.
    QVERIFY(shown_item_named(page, QStringLiteral("modeRow-collections")) != nullptr);
    QVERIFY(shown_item_named(page, QStringLiteral("modeRow-needsReview")) != nullptr);
    QVERIFY(shown_item_named(page, QStringLiteral("modeRow-favorites")) == nullptr);
    QVERIFY(QMetaObject::invokeMethod(model, "setFavorite", Q_ARG(QString, fixture.beta),
                                      Q_ARG(bool, true)));
    QTRY_VERIFY(shown_item_named(page, QStringLiteral("modeRow-favorites")) != nullptr);

    model->setProperty("displayMode", QStringLiteral("folders"));
    QQuickItem* header = nullptr;
    QTRY_VERIFY((header = shown_item_named(page, QStringLiteral("sectionHeader"))) != nullptr);
    QVERIFY(niratan::test::wait_until_clickable(header));
    QTest::mouseClick(&window, Qt::RightButton, Qt::NoModifier,
                      header->mapToScene(QPointF(60, header->height() / 2)).toPoint());
    QQuickItem* remove = nullptr;
    QTRY_VERIFY((remove = shown_control(window.contentItem(), "QQuickMenuItem",
                                        QStringLiteral("Remove Folder"))) != nullptr);
    QVERIFY(niratan::test::wait_until_clickable(remove));
    QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier,
                      remove->mapToScene(remove->boundingRect().center()).toPoint());

    auto* dialog = page->findChild<QObject*>(QStringLiteral("removeFolderDialog"));
    QVERIFY(dialog != nullptr);
    QTRY_VERIFY(dialog->property("opened").toBool());
    QVERIFY(dialog->property("title").toString().contains(QStringLiteral("Anime")));
    const QString message = dialog->property("message").toString();
    QVERIFY(message.contains(fixture.source));
    QVERIFY(message.contains(QStringLiteral("No file is deleted")));
    QQuickItem* confirm = shown_control(window.contentItem(), "QQuickAbstractButton",
                                        QStringLiteral("Remove Folder"));
    QVERIFY(confirm != nullptr);
    QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier,
                      confirm->mapToScene(confirm->boundingRect().center()).toPoint());
    QTRY_VERIFY(!model->property("hasSources").toBool());
    QVERIFY(QFile::exists(fixture.alpha) && QFile::exists(fixture.beta));

    // Under a subfolder's heading the command names the folder it removes.
    touch_file(fixture.source + QStringLiteral("/Season 1/Gamma.mp4"), 10);
    QVERIFY(QMetaObject::invokeMethod(
        model, "addFolders", Q_ARG(QList<QUrl>, QList<QUrl>{QUrl::fromLocalFile(fixture.source)})));
    const auto season = [page]() -> QQuickItem* {
        for (QQuickItem* item : items_named(page, QStringLiteral("sectionHeader"))) {
            if (item->property("title").toString() == QStringLiteral("Season 1")) {
                return item;
            }
        }
        return nullptr;
    };
    model->setProperty("searchText", QStringLiteral("Gamma"));
    QTRY_VERIFY(season() != nullptr);
    click(shown_item_named(season(), QStringLiteral("collectionActionsButton")));
    QTRY_VERIFY(shown_control(window.contentItem(), "QQuickMenuItem",
                              QStringLiteral("Remove Folder “Anime”")) != nullptr);
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    niratan::test::configure_qml_test_app();

    VideoLibraryViewTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_video_library_view.moc"
