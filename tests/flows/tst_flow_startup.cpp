// SPDX-License-Identifier: GPL-3.0-or-later
//
// Start-up of the shell, src/views/MainWindow.qml: the warm-up after the
// first frame sets up the web profile and creates the hidden reader and video
// windows. Opening a book from the bookshelf reveals its chapter, and a click
// on a word in the chapter opens the lookup, with real input in the real
// windows, both before the warm-up (the use creates what it needs at once,
// and the warm-up that follows leaves what it made in place) and after it
// (the use finds the windows in place).
//
// "Before the warm-up" is a shell created with warmsUp false, so the warm-up
// runs only once the test sets it. ctest runs each slot in a process of
// its own (tests/flows/CMakeLists.txt), so the first use before the warm-up
// also meets an untouched profile.
//
// The reader and the player stand beside the shell on the desktop, and closing
// the shell closes them.

#include "services/audio/web_audio_download.h"
#include "services/books/book_storage.h"
#include "services/dictionary/dictionary_store.h"
#include "services/profiles/profile_repository.h"
#include "services/settings/global_settings.h"
#include "services/storage/app_paths.h"
#include "viewmodels/reader/reader_view_model.h"
#include "views/dictionary/audio_scheme_handler.h"
#include "views/reader/reader_scheme_handler.h"

#include <QColor>
#include <QGuiApplication>
#include <QImage>
#include <QJSEngine>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTest>
#include <QWebEngineProfile>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <clocale>
#include <filesystem>
#include <memory>
#include <optional>
#include <utility>

#include <sqlite3.h>

#include "data_root.h"
#include "epub_fixture.h"
#include "yomitan_fixture.h"
#include "../support/quick_items.h"
#include "../support/qml_test_app.h"

using niratan::viewmodels::ReaderViewModel;

namespace {

const QString kWord = QStringLiteral("学校");
const QString kSentence = QStringLiteral("今日は学校に行きます。");

QStringList g_warnings;
QtMessageHandler g_previous_handler = nullptr;

void collect_qml_messages(QtMsgType type, const QMessageLogContext& context,
                          const QString& message) {
    if ((type == QtWarningMsg || type == QtCriticalMsg) &&
        message.contains(QStringLiteral(".qml"))) {
        g_warnings.append(message);
    }
    if (g_previous_handler != nullptr) {
        g_previous_handler(type, context, message);
    }
}

using niratan::test::named;

int web_views_under(QQuickItem* item) {
    int count = item->inherits("QQuickWebEngineView") ? 1 : 0;
    for (QQuickItem* child : item->childItems()) {
        count += web_views_under(child);
    }
    return count;
}

// The web views in the window's whole scene, its overlay included.
int web_view_count(QQuickWindow* window) {
    QQuickItem* root = window->contentItem();
    while (root->parentItem() != nullptr) {
        root = root->parentItem();
    }
    return web_views_under(root);
}

// Every web view in every window of the application.
int web_view_count() {
    int count = 0;
    for (QWindow* window : QGuiApplication::allWindows()) {
        if (auto* quick = qobject_cast<QQuickWindow*>(window)) {
            count += web_view_count(quick);
        }
    }
    return count;
}

bool handlers_installed() {
    QWebEngineProfile* profile = QWebEngineProfile::defaultProfile();
    return profile->urlSchemeHandler(QByteArrayLiteral("audio")) != nullptr &&
        profile->urlSchemeHandler(QByteArrayLiteral("dict")) != nullptr &&
        profile->urlSchemeHandler(QByteArrayLiteral("reader")) != nullptr;
}

QPoint center(QQuickItem* item) {
    return item->mapToScene(item->boundingRect().center()).toPoint();
}

void click(QQuickWindow* window, QQuickItem* item) {
    QVERIFY(item != nullptr);
    QVERIFY(item->isVisible());
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center(item));
}

QQuickWindow* child_window(QQuickWindow* main, const QString& name) {
    return main->findChild<QQuickWindow*>(name);
}

using niratan::test::write_probe_config;

}  // namespace

// Receives runJavaScript results from a QML web view.
class JsReceiver : public QObject {
    Q_OBJECT

   public:
    int request_id = 0;
    QVariant value;
    bool answered = false;

    Q_INVOKABLE void receive(int id, const QVariant& result) {
        if (id == request_id) {
            value = result;
            answered = true;
        }
    }
};

class FlowStartupTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void cleanup();

    void a_book_opens_and_looks_up_a_word_data();
    void a_book_opens_and_looks_up_a_word();
    void a_first_search_before_the_warm_up_shows_results();
    void closing_the_shell_closes_its_windows();
    void a_section_click_returns_to_its_page();
    void the_reader_shows_the_books_cover();
    void the_media_port_may_be_taken();

   private:
    // Creates the shell on the section; before the warm-up it never warms up on its own,
    // after it the test waits until both deferred windows exist.
    QQuickWindow* open_shell(bool warmed, int section = 1);
    QVariant run_js(QQuickItem* web, const QString& script);
    // The Go to panel shows each book's own cover, also after the gallery was
    // opened and after another book is.
    void check_covers();

    std::unique_ptr<QQmlEngine> engine_;
    std::unique_ptr<QObject> shell_;
    JsReceiver js_;
};

void FlowStartupTest::initTestCase() {
    g_previous_handler = qInstallMessageHandler(collect_qml_messages);
    const auto root = niratan::storage::data_root();
    QVERIFY(!root.empty());
    std::error_code created;
    std::filesystem::create_directories(root, created);
    QVERIFY(!created);

    const auto zip = root / "dictionary.zip";
    niratan::test::write_stored_zip(
        zip,
        {{"index.json", niratan::test::minimal_index("Probe")},
         {"term_bank_1.json", QByteArray(R"([["学校","がっこう","","",0,["school"],1,""]])")}});
    const auto imported =
        niratan::dictionary::DictionaryStore(niratan::storage::dictionaries_root()).import_zip(zip);
    QVERIFY2(imported.ok, imported.error.c_str());
    niratan::profiles::ProfileRepository profiles{root};
    const auto directory = profiles.profile_directory(std::string("default-ja"));
    QVERIFY(directory.has_value());
    QVERIFY(write_probe_config(*directory));

    const auto epub = root / "startup.epub";
    QVERIFY(niratan::test::write_epub(epub, "始まりの本", kSentence.toStdString(), "二章目です。"));
    const auto book = niratan::books::BookStorage(root).import_book(epub.string());
    QVERIFY2(book.book.has_value(), book.error.c_str());
}

void FlowStartupTest::cleanup() {
    shell_.reset();
    engine_.reset();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    ReaderViewModel* reader = ReaderViewModel::instance();
    if (reader->has_book()) {
        reader->closeBook();
    }
}

QQuickWindow* FlowStartupTest::open_shell(bool warmed, int section) {
    engine_ = std::make_unique<QQmlEngine>();
    QJSEngine::setObjectOwnership(&js_, QJSEngine::CppOwnership);
    engine_->globalObject().setProperty(QStringLiteral("startupTestReceiver"),
                                        engine_->newQObject(&js_));
    QQmlComponent component(engine_.get());
    component.loadFromModule(QStringLiteral("Niratan"), QStringLiteral("MainWindow"));
    QVariantMap properties{{QStringLiteral("sectionIndex"), section}};
    if (!warmed) {
        properties.insert(QStringLiteral("warmsUp"), false);
    }
    shell_.reset(component.createWithInitialProperties(properties));
    auto* window = qobject_cast<QQuickWindow*>(shell_.get());
    if (window == nullptr) {
        qWarning() << component.errors();
        return nullptr;
    }
    window->resize(1100, 760);
    if (!QTest::qWaitForWindowExposed(window)) {
        return nullptr;
    }
    window->requestActivate();
    if (warmed &&
        !QTest::qWaitFor([window] { return child_window(window, "videoWindow") != nullptr; },
                         QDeadlineTimer(20000))) {
        qWarning("the warm-up did not create the video window");
        return nullptr;
    }
    return window;
}

QVariant FlowStartupTest::run_js(QQuickItem* web, const QString& script) {
    js_.answered = false;
    js_.value = QVariant();
    const int id = ++js_.request_id;
    const QJSValue callback = qmlEngine(web)->evaluate(
        QStringLiteral("(function(result) { startupTestReceiver.receive(%1, result); })").arg(id));
    if (!QMetaObject::invokeMethod(web, "runJavaScript", Q_ARG(QString, script),
                                   Q_ARG(QJSValue, callback))) {
        return {};
    }
    if (!QTest::qWaitFor([this] { return js_.answered; }, QDeadlineTimer(5000))) {
        return {};
    }
    return js_.value;
}

void FlowStartupTest::a_book_opens_and_looks_up_a_word_data() {
    QTest::addColumn<bool>("warmed");
    QTest::newRow("before the warm-up") << false;
    QTest::newRow("after the warm-up") << true;
}

void FlowStartupTest::a_book_opens_and_looks_up_a_word() {
    QFETCH(bool, warmed);
    QQuickWindow* window = open_shell(warmed);
    QVERIFY(window != nullptr);
    QQuickWindow* warmed_reader = child_window(window, "readerWindow");
    if (warmed) {
        QVERIFY(warmed_reader != nullptr);
    } else {
        QVERIFY(warmed_reader == nullptr);
        QCOMPARE(web_view_count(), 0);
    }

    QQuickItem* card = nullptr;
    QTRY_VERIFY((card = named(window, QStringLiteral("libraryBookCard"))) != nullptr &&
                card->isVisible());
    click(window, card);

    QQuickWindow* reader = child_window(window, "readerWindow");
    QVERIFY2(reader != nullptr, "the first click did not open the reader");
    if (warmed) {
        QCOMPARE(reader, warmed_reader);
    }
    QTRY_VERIFY(reader->isVisible());
    QVERIFY(QTest::qWaitForWindowExposed(reader));
    ReaderViewModel* model = ReaderViewModel::instance();
    QVERIFY(model->has_book());
    QQuickItem* web = named(reader, QStringLiteral("readerWeb"));
    QVERIFY(web != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(
        !model->restoring() &&
            run_js(web,
                   QStringLiteral("document.documentElement.hasAttribute('data-niratan-restored')"))
                .toBool(),
        15000);

    // A click on the word in the chapter looks it up.
    const QVariantList point =
        run_js(web,
               QStringLiteral("(function() {"
                              " const walker = document.createTreeWalker(document.body,"
                              " NodeFilter.SHOW_TEXT);"
                              " let node;"
                              " while ((node = walker.nextNode())) {"
                              "  const at = node.textContent.indexOf('%1');"
                              "  if (at < 0) continue;"
                              "  const range = document.createRange();"
                              "  range.setStart(node, at); range.setEnd(node, at + 1);"
                              "  const r = range.getBoundingClientRect();"
                              "  return [r.left + r.width / 2, r.top + r.height / 2];"
                              " }"
                              " return [];"
                              "})()")
                   .arg(kWord))
            .toList();
    QCOMPARE(point.size(), 2);
    QSignalSpy lookup(model, &ReaderViewModel::lookupRequested);
    QTest::mouseClick(
        reader, Qt::LeftButton, Qt::NoModifier,
        web->mapToScene(QPointF(point.at(0).toDouble(), point.at(1).toDouble())).toPoint());
    QTRY_COMPARE_WITH_TIMEOUT(lookup.size(), 1, 5000);
    QVERIFY(lookup.first().at(0).toString().startsWith(kWord));
    QQuickItem* surface = named(reader, QStringLiteral("readerLookupSurface"));
    QVERIFY(surface != nullptr);
    QTRY_VERIFY(surface->isVisible());
    QVERIFY(handlers_installed());

    // The warm-up that follows a first use keeps the open reader and adds
    // the hidden video window.
    if (!warmed) {
        QVERIFY(window->setProperty("warmsUp", true));
        QTRY_VERIFY_WITH_TIMEOUT(child_window(window, "videoWindow") != nullptr, 20000);
        QCOMPARE(child_window(window, "readerWindow"), reader);
        QCOMPARE(window->findChildren<QQuickWindow*>(QStringLiteral("readerWindow")).size(), 1);
        QVERIFY(reader->isVisible());
        QVERIFY(model->has_book());
        QVERIFY(surface->isVisible());
        QVERIFY(!child_window(window, "videoWindow")->isVisible());
    }

    reader->close();
    QTRY_VERIFY(!reader->isVisible());
    QVERIFY2(g_warnings.isEmpty(), qPrintable(g_warnings.join(QLatin1Char('\n'))));
}

// The Dictionary section opens without starting the web engine; its first
// search does, and shows its results.
void FlowStartupTest::a_first_search_before_the_warm_up_shows_results() {
    QQuickWindow* window = open_shell(false, 2);
    QVERIFY(window != nullptr);
    QCOMPARE(web_view_count(), 0);
    QVERIFY(!handlers_installed());

    QQuickItem* field = named(window, QStringLiteral("field"));
    QVERIFY(field != nullptr);
    field->forceActiveFocus();
    field->setProperty("text", kWord);
    QTest::keyClick(window, Qt::Key_Return);

    QQuickItem* results = nullptr;
    QTRY_VERIFY((results = named(window, QStringLiteral("results"))) != nullptr);
    QTRY_VERIFY(results->isVisible());
    QTRY_COMPARE_WITH_TIMEOUT(
        run_js(results, QStringLiteral("window.lookupEntries?.[0]?.expression")).toString(), kWord,
        15000);
    QVERIFY(handlers_installed());
    QVERIFY2(g_warnings.isEmpty(), qPrintable(g_warnings.join(QLatin1Char('\n'))));
}

// A window tied to the shell stays above it and is minimised with it. Untied
// ones would keep the application running, so the shell closes them, and each
// saves what it closes with.
void FlowStartupTest::closing_the_shell_closes_its_windows() {
    QQuickWindow* window = open_shell(true);
    QVERIFY(window != nullptr);
    QQuickWindow* reader = child_window(window, "readerWindow");
    QQuickWindow* video = child_window(window, "videoWindow");
    QVERIFY(reader != nullptr && video != nullptr);
    QCOMPARE(reader->transientParent(), nullptr);
    QCOMPARE(video->transientParent(), nullptr);

    QQuickItem* card = nullptr;
    QTRY_VERIFY((card = named(window, QStringLiteral("libraryBookCard"))) != nullptr &&
                card->isVisible());
    click(window, card);
    QTRY_VERIFY(reader->isVisible());
    ReaderViewModel* model = ReaderViewModel::instance();
    QTRY_VERIFY_WITH_TIMEOUT(!model->restoring(), 15000);
    model->goToChapter(1);
    QTRY_VERIFY_WITH_TIMEOUT(!model->restoring(), 15000);
    video->show();
    QVERIFY(QTest::qWaitForWindowExposed(video));
    QSignalSpy video_closed(video, SIGNAL(videoClosed()));

    window->close();
    QTRY_VERIFY(!window->isVisible());
    QVERIFY(!reader->isVisible());
    QVERIFY(!video->isVisible());
    QCOMPARE(video_closed.size(), 1);
    const auto bookmark = niratan::books::BookStorage(niratan::storage::data_root())
                              .load_bookmark(model->book_folder().toStdString());
    QVERIFY(bookmark.has_value());
    QCOMPARE(bookmark->chapter_index, 1);
}

// A click on the selected section leaves the Statistics page over it, and one
// on Dictionary is followed by typing; the arrow keys walk on.
void FlowStartupTest::a_section_click_returns_to_its_page() {
    QQuickWindow* window = open_shell(false, 0);
    QVERIFY(window != nullptr);
    // The main sidebar's rows are the ones with a second line.
    const auto section_row = [window](const QString& title) -> QQuickItem* {
        for (QQuickItem* item : niratan::test::visual_items(window->contentItem())) {
            if (item->property("title").toString() == title &&
                !item->property("detail").toString().isEmpty()) {
                return item;
            }
        }
        return nullptr;
    };
    QQuickItem* stack =
        niratan::test::find_type(window->contentItem(), QLatin1StringView("SectionStack"));
    QVERIFY(stack != nullptr);
    QVERIFY(QMetaObject::invokeMethod(stack, "pushStatistics"));
    QTRY_COMPARE(stack->property("depth").toInt(), 2);
    QTRY_VERIFY(!stack->property("busy").toBool());
    click(window, section_row(QStringLiteral("Home")));
    QTRY_COMPARE(stack->property("depth").toInt(), 1);

    click(window, section_row(QStringLiteral("Dictionary")));
    QTRY_COMPARE(window->property("sectionIndex").toInt(), 2);
    QTest::keyClick(window, Qt::Key_A);
    QCOMPARE(named(window, QStringLiteral("field"))->property("text").toString(),
             QStringLiteral("a"));

    click(window, section_row(QStringLiteral("Bookshelf")));
    QTest::keyClick(window, Qt::Key_Down);
    QTest::keyClick(window, Qt::Key_Down);
    QCOMPARE(window->property("sectionIndex").toInt(), 3);
}

namespace {

// A second book, and a plain cover of its own colour for either.
bool add_cover(const niratan::books::BookStorage& storage, const std::string& folder,
               Qt::GlobalColor color) {
    const auto directory = storage.book_directory(folder);
    auto book = storage.load_metadata(folder);
    if (!directory || !book) {
        return false;
    }
    QImage image(120, 180, QImage::Format_RGB32);
    image.fill(color);
    book->cover = "Books/" + folder + "/cover #1.png";
    return image.save(QString::fromStdString((*directory / "cover #1.png").string())) &&
        storage.save_metadata(*book);
}

}  // namespace

void FlowStartupTest::check_covers() {
    const auto root = niratan::storage::data_root();
    const niratan::books::BookStorage storage(root);
    const auto epub = root / "covers.epub";
    QVERIFY(niratan::test::write_epub(epub, "別の本", "一章", "二章"));
    const auto imported = storage.import_book(epub.string());
    QVERIFY2(imported.book.has_value(), imported.error.c_str());
    const std::string other = imported.book->folder;
    std::string first;
    for (const auto& book : storage.load_all_books()) {
        if (book.folder != other) {
            first = book.folder;
        }
    }
    QVERIFY(add_cover(storage, first, Qt::red));
    QVERIFY(add_cover(storage, other, Qt::blue));

    QQuickWindow* window = open_shell(false);
    QVERIFY(window != nullptr);
    ReaderViewModel* model = ReaderViewModel::instance();
    QQuickWindow* reader = nullptr;
    const auto open_book = [&](const std::string& folder) {
        QVERIFY(QMetaObject::invokeMethod(window, "openReader",
                                          Q_ARG(QVariant, QString::fromStdString(folder))));
        reader = child_window(window, "readerWindow");
        QVERIFY(reader != nullptr && QTest::qWaitForWindowExposed(reader));
        QTRY_VERIFY_WITH_TIMEOUT(!model->restoring(), 15000);
    };
    // The cover in the Go to panel, by the colour drawn at its centre.
    const auto shows = [&](Qt::GlobalColor color) {
        QObject* page = named(reader, QStringLiteral("readerWeb"))->parentItem();
        page->setProperty("activeTool", QStringLiteral("goTo"));
        const bool shown = QTest::qWaitFor([&] {
            QQuickItem* cover = named(reader, QStringLiteral("goToCover"));
            return cover != nullptr && cover->isVisible() &&
                QColor(reader->grabWindow().pixelColor(
                    center(cover) * reader->devicePixelRatio())) == QColor(color);
        });
        page->setProperty("activeTool", QString());
        return shown;
    };
    open_book(first);
    if (QTest::currentTestFailed()) {
        return;
    }
    QVERIFY2(shows(Qt::red), "just opened");
    model->loadGallery();
    QTRY_VERIFY(!model->gallery_loading());
    QVERIFY2(shows(Qt::red), "after the gallery");
    open_book(other);
    if (QTest::currentTestFailed()) {
        return;
    }
    QVERIFY2(shows(Qt::blue), "another book");
}

void FlowStartupTest::the_reader_shows_the_books_cover() {
    ReaderViewModel::instance(0);
    check_covers();
}

// Another program, or a second copy of this one, holds the port the reader's
// media are served on. The covers show, and the local word audio is still found
// for the popup and for a card.
void FlowStartupTest::the_media_port_may_be_taken() {
    QTcpServer other;
    QVERIFY(other.listen(QHostAddress::Any, 0));
    const auto path = niratan::storage::data_root() / "Audio/android.db";
    QVERIFY(std::filesystem::create_directories(path.parent_path()));
    sqlite3* handle = nullptr;
    const int opened = sqlite3_open(path.c_str(), &handle);
    const std::unique_ptr<sqlite3, decltype(&sqlite3_close)> db(handle, &sqlite3_close);
    QCOMPARE(opened, SQLITE_OK);
    QCOMPARE(sqlite3_exec(db.get(),
                          "CREATE TABLE entries(expression, reading, source, file);"
                          "CREATE TABLE android(source, file, data);"
                          "INSERT INTO entries VALUES ('学校', 'がっこう', 'Test', 'word.mp3');"
                          "INSERT INTO android VALUES ('Test', 'word.mp3', x'494433');",
                          nullptr, nullptr, nullptr),
             SQLITE_OK);
    QCOMPARE(niratan::settings::GlobalSettings::at_data_root().save_enable_local_audio(true),
             niratan::settings::StoreError::none);
    ReaderViewModel::instance(other.serverPort());
    check_covers();
    if (QTest::currentTestFailed()) {
        return;
    }

    auto* window = qobject_cast<QQuickWindow*>(shell_.get());
    window->setProperty("sectionIndex", 2);
    QQuickItem* field = nullptr;
    QTRY_VERIFY((field = named(window, QStringLiteral("field"))) != nullptr);
    window->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(window));
    field->forceActiveFocus();
    field->setProperty("text", kWord);
    QTest::keyClick(window, Qt::Key_Return);
    QQuickItem* results = nullptr;
    QTRY_VERIFY((results = named(window, QStringLiteral("results"))) != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(
        run_js(results, QStringLiteral("window.lookupEntries?.[0]?.expression")).toString(), kWord,
        15000);
    run_js(results,
           QStringLiteral("window.foundAudio = null; fetchAudioUrl('学校', 'がっこう')"
                          ".then(url => { window.foundAudio = url ?? 'none'; }); 1"));
    QString url;
    QTRY_VERIFY_WITH_TIMEOUT(
        !(url = run_js(results, QStringLiteral("window.foundAudio")).toString()).isEmpty(), 15000);
    QVERIFY2(url.startsWith(QStringLiteral("http://localhost:")), qPrintable(url));

    niratan::audio::WebAudioDownload download;
    std::optional<QByteArray> audio;
    bool done = false;
    download.get(QUrl(url), [&](std::optional<QByteArray> data) {
        audio = std::move(data);
        done = true;
    });
    QTRY_VERIFY(done);
    QCOMPARE(audio, std::optional(QByteArray("ID3")));
}

int main(int argc, char* argv[]) {
    niratan::test::TempDataRoot root;
    if (!root.isValid()) {
        return 1;
    }
    niratan::ui::register_popup_url_schemes();
    niratan::ui::register_reader_url_schemes();
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    niratan::test::configure_qml_test_app();
    QGuiApplication::setQuitOnLastWindowClosed(false);
    FlowStartupTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_flow_startup.moc"
