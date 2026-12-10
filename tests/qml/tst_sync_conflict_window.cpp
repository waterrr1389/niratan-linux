// SPDX-License-Identifier: GPL-3.0-or-later
//
// The ttu progress conflict prompt in its real windows, driven by real input:
// the owner's decisions recorded in viewmodels/sync/sync_settings_view_model.h
// (Swift has no ttu prompt; the wording and the two answers follow
// Features/Sync/Fushi/FushiConflictResolutionView.swift). The process sync
// model talks to a local fake Drive through set_instance_drive_base, with
// credentials stored in the temporary data root.
//
// The book "book" has a ten-character first chapter and a 1000-character
// second one. This device holds 505 characters (50% of the book); Drive
// holds 250 (its progress file says 0.25), which resolves to chapter 1 at
// progress 0.24.

#include "fakes/fake_drive_server.h"
#include "fakes/oauth_fixture.h"
#include "services/books/book_storage.h"
#include "services/storage/app_paths.h"
#include "services/sync/oauth_credentials.h"
#include "viewmodels/reader/reader_view_model.h"
#include "viewmodels/sync/sync_settings_view_model.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>
#include <QUrlQuery>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <algorithm>
#include <clocale>
#include <cmath>
#include <filesystem>
#include <format>
#include <memory>
#include <string>

#include "data_root.h"
#include "epub_fixture.h"

using niratan::viewmodels::ReaderViewModel;
using niratan::viewmodels::SyncSettingsViewModel;

namespace {

const QString kFolder = QStringLiteral("book");
constexpr int kFirstCharacters = 10;
constexpr int kSecondCharacters = 1000;
constexpr std::int64_t kRemoteMs = 1690000000000;
constexpr double kUnixReference = 978307200.0;
constexpr auto kFolderMime = "application/vnd.google-apps.folder";

niratan::books::BookStorage storage() {
    return niratan::books::BookStorage(niratan::storage::data_root());
}

std::filesystem::path book_root() {
    return niratan::storage::data_root() / "Books" / kFolder.toStdString();
}

bool write_file(const std::filesystem::path& path, const QByteArray& data) {
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    QFile file(QString::fromStdString(path.string()));
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(data) == data.size();
}

bool write_settings() {
    const QJsonObject settings{
        {"enableSync", true},
        {"enableAutoSync", true},
        {"syncMode", "Auto"},
        {"syncUploadBooks", false},
        {"statisticsEnableSync", false},
        {"sasayakiEnableSync", false},
        {"googleClientId", oauth_fixture::client_id},
    };
    return write_file(niratan::storage::data_root() / "settings.json",
                      QJsonDocument(settings).toJson()) &&
        niratan::sync::CredentialsStore(niratan::storage::data_root() / "sync/credentials.json")
            .save({"access", "refresh", oauth_fixture::client_id, {}});
}

bool make_book() {
    niratan::books::BookMetadata book;
    book.id = "book";
    book.folder = kFolder.toStdString();
    book.title = "My Book";
    book.epub = "book.epub";
    const auto directory = storage().book_directory(book.folder);
    if (!directory || !QDir().mkpath(QString::fromStdString(directory->string()))) {
        return false;
    }
    std::string first;
    std::string second;
    for (int index = 0; index < kFirstCharacters; ++index) {
        first += "あ";
    }
    for (int index = 0; index < kSecondCharacters; ++index) {
        second += "い";
    }
    if (!niratan::test::write_epub(*directory / "book.epub", "My Book", first, second)) {
        return false;
    }
    niratan::books::BookInfo info;
    info.character_count = kFirstCharacters + kSecondCharacters;
    info.chapter_info.emplace("first.xhtml",
                              niratan::books::ChapterInfo{0, 0, kFirstCharacters, {}});
    info.chapter_info.emplace(
        "second.xhtml", niratan::books::ChapterInfo{1, kFirstCharacters, kSecondCharacters, {}});
    return storage().save_metadata(book) && storage().save_book_info(book.folder, info);
}

// This device at 505 characters, stamped at ms.
bool write_local(std::int64_t ms) {
    return storage().save_bookmark(kFolder.toStdString(),
                                   {1, 0.495, 505, ms / 1000.0 - kUnixReference});
}

// The last agreed dates, in ttu_baseline.h's file format.
bool write_baseline(std::int64_t local, std::int64_t remote) {
    const QJsonObject object{{"localModified", qint64{local}}, {"remoteModified", qint64{remote}}};
    return write_file(book_root() / "ttu_sync_baseline.json", QJsonDocument(object).toJson());
}

// Drive's progress file: 250 characters at ms.
void put_remote(FakeDriveServer& server, std::int64_t ms) {
    const auto json = std::format(
        R"({{"dataId":7,"exploredCharCount":250,"progress":0.25,"lastBookmarkModified":{}}})", ms);
    server.put_file("p", QString::fromStdString(std::format("progress_1_6_{}_0.25.json", ms)),
                    "book-id", QByteArray::fromStdString(json));
}

void collect(QQuickItem* item, const QString& name, QList<QQuickItem*>& out) {
    if (item == nullptr) {
        return;
    }
    if (item->objectName() == name) {
        out.append(item);
    }
    for (QQuickItem* child : item->childItems()) {
        collect(child, name, out);
    }
}

QQuickItem* named(QQuickWindow* window, const QString& name) {
    QList<QQuickItem*> found;
    collect(window ? window->contentItem() : nullptr, name, found);
    for (QQuickItem* item : found) {
        if (item->isVisible()) {
            return item;
        }
    }
    return found.isEmpty() ? nullptr : found.first();
}

QObject* dialog_in(QQuickWindow* window) {
    return window ? window->findChild<QObject*>(QStringLiteral("syncConflictDialog")) : nullptr;
}

bool dialog_open(QQuickWindow* window) {
    const auto* dialog = dialog_in(window);
    return dialog != nullptr && dialog->property("opened").toBool();
}

void click(QQuickWindow* window, QQuickItem* item, Qt::MouseButton button = Qt::LeftButton) {
    QVERIFY(item != nullptr);
    QVERIFY(item->isVisible());
    QTest::mouseClick(window, button, Qt::NoModifier,
                      item->mapToScene(item->boundingRect().center()).toPoint());
}

QString revision(const ReaderViewModel& reader) {
    return QUrlQuery(QUrl(reader.chapter_url())).queryItemValue(QStringLiteral("v"));
}

void complete_restore(ReaderViewModel& reader) {
    const QJsonObject data{{"token", revision(reader)}};
    reader.message(QStringLiteral("restoreCompleted"),
                   QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)));
}

qsizetype uploads_since(const FakeDriveServer& server, qsizetype start) {
    qsizetype count = 0;
    for (auto i = start; i < server.requests().size(); ++i) {
        count += server.requests().at(i).path.startsWith(QStringLiteral("/upload/")) ? 1 : 0;
    }
    return count;
}

}  // namespace

class SyncConflictWindowTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void init();
    void cleanup();

    void reader_open_conflict_is_answered_in_the_reader();
    void reader_close_conflict_is_answered_in_the_library();
    void bookshelf_sync_conflict_keeps_input_and_decides_later();
    void reading_uploads_while_the_reader_stays_open();

   private:
    bool show_reader();
    bool show_library();

    oauth_fixture::Environment environment_;
    niratan::test::TempDataRoot data_root_;
    FakeDriveServer server_;
    ReaderViewModel* reader_ = nullptr;
    SyncSettingsViewModel* sync_ = nullptr;
    QQmlEngine engine_;
    std::unique_ptr<QObject> reader_object_;
    QQuickWindow* reader_window_ = nullptr;
    std::unique_ptr<QQuickWindow> library_window_;
    QQuickItem* library_page_ = nullptr;
};

void SyncConflictWindowTest::initTestCase() {
    QVERIFY(data_root_.isValid());
    QVERIFY(write_settings());
    QVERIFY(make_book());
    QVERIFY(server_.start());
    server_.enable_tree();
    server_.put_file("root-id", "ttu-reader-data", "root", {}, kFolderMime);
    server_.put_file("book-id", "My Book", "root-id", {}, kFolderMime);
    SyncSettingsViewModel::set_instance_drive_base(server_.base_url());
    sync_ = SyncSettingsViewModel::instance();
    QVERIFY(sync_);
    QVERIFY(sync_->auto_sync_enabled());
    QVERIFY(sync_->authenticated());
    reader_ = ReaderViewModel::instance(0);
    QVERIFY(reader_);
}

void SyncConflictWindowTest::init() {
    put_remote(server_, kRemoteMs);
}

void SyncConflictWindowTest::cleanup() {
    sync_->set_reader_upload_delay(std::chrono::seconds(30));
    if (sync_->hasConflict()) {
        sync_->decideLater();
    }
    QTRY_VERIFY_WITH_TIMEOUT(!sync_->syncing(), 5000);
    if (reader_->has_book()) {
        reader_->closeBook();
    }
    reader_object_.reset();
    reader_window_ = nullptr;
    library_window_.reset();
    library_page_ = nullptr;
}

bool SyncConflictWindowTest::show_reader() {
    QQmlComponent component(
        &engine_, QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/shell/ReaderWindow.qml")));
    if (component.isError()) {
        qWarning() << component.errors();
        return false;
    }
    reader_object_.reset(component.create());
    reader_window_ = qobject_cast<QQuickWindow*>(reader_object_.get());
    if (reader_window_ == nullptr) {
        return false;
    }
    reader_window_->show();
    return QTest::qWaitForWindowExposed(reader_window_);
}

bool SyncConflictWindowTest::show_library() {
    library_window_ = std::make_unique<QQuickWindow>();
    library_window_->resize(1100, 720);
    QQmlComponent component(
        &engine_, QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/pages/LibraryPage.qml")));
    if (component.isError()) {
        qWarning() << component.errors();
        return false;
    }
    std::unique_ptr<QObject> object(component.beginCreate(engine_.rootContext()));
    auto* item = qobject_cast<QQuickItem*>(object.get());
    if (item == nullptr) {
        return false;
    }
    object.release();
    item->setParent(library_window_.get());
    item->setParentItem(library_window_->contentItem());
    item->setSize(QSizeF(1100, 720));
    component.completeCreate();
    if (component.isError()) {
        qWarning() << component.errors();
        return false;
    }
    library_page_ = item;
    library_window_->show();
    return QTest::qWaitForWindowExposed(library_window_.get());
}

// Opening a book whose two sides both moved asks over the open book; the
// dialog shows both positions, and clicking "use the other device" moves
// the open book to Drive's position without uploading anything.
void SyncConflictWindowTest::reader_open_conflict_is_answered_in_the_reader() {
    // Minutes apart, so the dates read differently at the dialog's precision.
    QVERIFY(write_local(kRemoteMs + 180000));
    QVERIFY(write_baseline(kRemoteMs - 10000, kRemoteMs - 10000));
    QVERIFY(show_reader());
    const auto start = server_.requests().size();
    QVERIFY(reader_->openBook(kFolder));
    complete_restore(*reader_);
    QTRY_VERIFY_WITH_TIMEOUT(dialog_open(reader_window_), 5000);
    QCOMPARE(sync_->conflictPlace(), QStringLiteral("reader"));

    auto* local_percent = named(reader_window_, QStringLiteral("syncConflictLocalPercent"));
    auto* remote_percent = named(reader_window_, QStringLiteral("syncConflictRemotePercent"));
    auto* local_date = named(reader_window_, QStringLiteral("syncConflictLocalDate"));
    auto* remote_date = named(reader_window_, QStringLiteral("syncConflictRemoteDate"));
    QVERIFY(local_percent && remote_percent && local_date && remote_date);
    QVERIFY2(local_percent->property("text").toString().contains(QStringLiteral("50")),
             qPrintable(local_percent->property("text").toString()));
    QVERIFY2(remote_percent->property("text").toString().contains(QStringLiteral("25")),
             qPrintable(remote_percent->property("text").toString()));
    QVERIFY(!local_date->property("text").toString().isEmpty());
    QVERIFY(!remote_date->property("text").toString().isEmpty());
    QVERIFY(local_date->property("text") != remote_date->property("text"));

    click(reader_window_, named(reader_window_, QStringLiteral("syncConflictUseOtherButton")));
    QTRY_VERIFY_WITH_TIMEOUT(!sync_->hasConflict() && !sync_->syncing(), 5000);
    QTRY_COMPARE_WITH_TIMEOUT(reader_->chapter_index(), 1, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(std::abs(reader_->chapter_progress() - 0.24) < 1e-9, 5000);
    QTRY_VERIFY(!dialog_open(reader_window_));
    QCOMPARE(uploads_since(server_, start), 0);
    QVERIFY(sync_->syncError().isEmpty());
}

// Closing the reader after Drive moved uploads nothing and asks in the main
// window; clicking "keep this device" there uploads this device's position.
void SyncConflictWindowTest::reader_close_conflict_is_answered_in_the_library() {
    QVERIFY(write_local(kRemoteMs));
    QVERIFY(write_baseline(kRemoteMs, kRemoteMs));
    QVERIFY(show_library());
    QVERIFY(show_reader());
    QSignalSpy opened(sync_, &SyncSettingsViewModel::readerSyncFinished);
    QVERIFY(reader_->openBook(kFolder));
    complete_restore(*reader_);
    QTRY_COMPARE_WITH_TIMEOUT(opened.size(), 1, 5000);
    QVERIFY(!sync_->hasConflict());
    QTRY_VERIFY(!sync_->syncing());

    // Another device uploads while this one reads on.
    put_remote(server_, kRemoteMs + 5000);
    reader_->updateChapterProgress(0.7);
    QVERIFY(reader_->bookmark_edited());
    const auto start = server_.requests().size();
    reader_window_->close();
    QTRY_VERIFY_WITH_TIMEOUT(sync_->hasConflict(), 5000);
    QTRY_VERIFY(!sync_->syncing());
    QCOMPARE(uploads_since(server_, start), 0);
    QCOMPARE(sync_->conflictPlace(), QStringLiteral("library"));
    QTRY_VERIFY_WITH_TIMEOUT(dialog_open(library_window_.get()), 5000);
    QVERIFY(!dialog_open(reader_window_));

    QSignalSpy resolved(sync_, &SyncSettingsViewModel::conflictResolved);
    click(library_window_.get(),
          named(library_window_.get(), QStringLiteral("syncConflictKeepButton")));
    QTRY_COMPARE_WITH_TIMEOUT(resolved.size(), 1, 5000);
    QTRY_VERIFY(!dialog_open(library_window_.get()));
    const auto& requests = server_.requests();
    const auto patch = std::find_if(requests.begin() + start, requests.end(), [](const auto& r) {
        return r.method == "PATCH" && r.path == QStringLiteral("/upload/drive/v3/files/p");
    });
    QVERIFY(patch != requests.end());
    const auto media = QJsonDocument::fromJson(patch->media).object();
    QCOMPARE(media.value("exploredCharCount").toInt(), kFirstCharacters + 700);
    QVERIFY(media.value("lastBookmarkModified").toInteger() > kRemoteMs + 5000);
}

// The bookshelf Sync entry asks in the main window. While the dialog is
// open a click on the book beneath does not reach it; "decide later"
// closes it and changes nothing.
void SyncConflictWindowTest::bookshelf_sync_conflict_keeps_input_and_decides_later() {
    QVERIFY(write_local(kRemoteMs + 3000));
    QVERIFY(write_baseline(kRemoteMs - 10000, kRemoteMs - 10000));
    QVERIFY(show_library());
    auto* window = library_window_.get();
    QSignalSpy book_opened(library_page_, SIGNAL(bookOpened(QString)));
    QQuickItem* card = nullptr;
    QTRY_VERIFY((card = named(window, QStringLiteral("libraryBookCard"))) != nullptr);
    // Uncovered, a click on the card opens the book.
    click(window, card);
    QTRY_COMPARE(book_opened.size(), 1);

    click(window, card, Qt::RightButton);
    QQuickItem* sync_item = nullptr;
    QTRY_VERIFY((sync_item = named(window, QStringLiteral("bookSyncItem"))) != nullptr &&
                sync_item->isVisible());
    QTest::qWait(300);
    const auto start = server_.requests().size();
    click(window, sync_item);
    QTRY_VERIFY_WITH_TIMEOUT(dialog_open(window), 5000);
    QTRY_VERIFY(!sync_->syncing());
    QCOMPARE(sync_->conflictPlace(), QStringLiteral("library"));

    click(window, card);
    QTest::qWait(300);
    QCOMPARE(book_opened.size(), 1);
    QVERIFY(dialog_open(window));
    QVERIFY(sync_->hasConflict());

    click(window, named(window, QStringLiteral("syncConflictDecideLaterButton")));
    QTRY_VERIFY(!dialog_open(window));
    QVERIFY(!sync_->hasConflict());
    QTest::qWait(200);
    QCOMPARE(uploads_since(server_, start), 0);
    QCOMPARE(storage().load_bookmark(kFolder.toStdString()),
             (std::optional{niratan::books::Bookmark{
                 1, 0.495, 505, (kRemoteMs + 3000) / 1000.0 - kUnixReference}}));
}

// Upload while reading: a page the reader saves in its real window reaches
// Drive after the delay through ReaderPage's relay, while the window stays
// open (NativeReaderView.scheduleAutoExport).
void SyncConflictWindowTest::reading_uploads_while_the_reader_stays_open() {
    QVERIFY(write_local(kRemoteMs));
    QVERIFY(write_baseline(kRemoteMs, kRemoteMs));
    sync_->set_reader_upload_delay(std::chrono::milliseconds(200));
    QVERIFY(show_reader());
    QSignalSpy opened(sync_, &SyncSettingsViewModel::readerSyncFinished);
    QVERIFY(reader_->openBook(kFolder));
    complete_restore(*reader_);
    QTRY_COMPARE_WITH_TIMEOUT(opened.size(), 1, 5000);
    QTRY_VERIFY(!sync_->syncing());
    const auto start = server_.requests().size();
    reader_->updateChapterProgress(0.7);
    QCOMPARE(uploads_since(server_, start), 0);
    QTRY_VERIFY_WITH_TIMEOUT(uploads_since(server_, start) > 0, 15000);
    QTRY_VERIFY(!sync_->syncing());
    const auto& requests = server_.requests();
    const auto patch = std::find_if(requests.begin() + start, requests.end(), [](const auto& r) {
        return r.method == "PATCH" && r.path == QStringLiteral("/upload/drive/v3/files/p");
    });
    QVERIFY(patch != requests.end());
    QCOMPARE(QJsonDocument::fromJson(patch->media).object().value("exploredCharCount").toInt(),
             kFirstCharacters + 700);
    QVERIFY(reader_window_->isVisible());
    QVERIFY(!sync_->hasConflict());
}

int main(int argc, char* argv[]) {
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    QGuiApplication::setApplicationName(QStringLiteral("NiratanTest"));
    QGuiApplication::setOrganizationName(QStringLiteral("niratan"));
    QGuiApplication::setQuitOnLastWindowClosed(false);
    QQuickStyle::setStyle(QStringLiteral("NiratanStyle"));
    SyncConflictWindowTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_sync_conflict_window.moc"
