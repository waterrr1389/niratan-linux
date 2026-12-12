// SPDX-License-Identifier: GPL-3.0-or-later
//
// Start-up order of the shell, src/views/MainWindow.qml: the main window's
// first frame comes before any web view exists or the web profile has its
// scheme handlers, and the warm-up after that frame sets up the profile and
// creates the hidden reader and video windows. Every first use works with
// real input in the real windows, both before the warm-up (the use creates
// what it needs at once, and the warm-up that follows leaves what it made in
// place) and after it (the use finds the windows in place):
//
// - opening a book from the bookshelf reveals its chapter, and a click on a
//   word in the chapter opens the lookup (NativeMac/ReaderWindowPresenter
//   .swift makeWindow, NativeReaderView's textSelected);
// - opening a video from the Video section and a click on a subtitle word
//   opens the lookup (VideoWindowPresenter.open,
//   InteractiveSubtitleTextView.mouseDown);
// - the Dictionary section searches and shows the result document
//   (DictionarySearchView.runLookup).
//
// Niratan has no start-up counterpart; the Mac app's WebKit needs no
// profile. "Before the warm-up" is a shell created with webWarmUpStarted
// already set, so the warm-up never runs on its own. ctest runs each slot in
// a process of its own (tests/flows/CMakeLists.txt), so each first use before
// the warm-up also meets an untouched profile; only the first slot, which is
// also first in a run of the whole executable, asserts the untouched profile.

#include "services/books/book_storage.h"
#include "services/dictionary/dictionary_store.h"
#include "services/profiles/profile_repository.h"
#include "services/storage/app_paths.h"
#include "services/video/library_catalog.h"
#include "viewmodels/reader/reader_view_model.h"
#include "views/dictionary/audio_scheme_handler.h"
#include "views/reader/reader_scheme_handler.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJSEngine>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRect>
#include <QScreen>
#include <QSignalSpy>
#include <QTest>
#include <QThread>
#include <QUrl>
#include <QWebEngineProfile>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <algorithm>
#include <clocale>
#include <cmath>
#include <filesystem>
#include <memory>

#include "data_root.h"
#include "epub_fixture.h"
#include "yomitan_fixture.h"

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

void collect(QQuickItem* item, const QString& name, QList<QQuickItem*>& found) {
    if (item == nullptr) {
        return;
    }
    if (item->objectName() == name) {
        found.append(item);
    }
    for (QQuickItem* child : item->childItems()) {
        collect(child, name, found);
    }
}

// The first visible item named `name` in the window, else the first one.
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

QQuickItem* find_type(QQuickItem* item, QLatin1StringView type) {
    if (QLatin1StringView(item->metaObject()->className()).startsWith(type)) {
        return item;
    }
    for (QQuickItem* child : item->childItems()) {
        if (QQuickItem* found = find_type(child, type)) {
            return found;
        }
    }
    return nullptr;
}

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

bool no_handler_installed() {
    QWebEngineProfile* profile = QWebEngineProfile::defaultProfile();
    return profile->urlSchemeHandler(QByteArrayLiteral("audio")) == nullptr &&
        profile->urlSchemeHandler(QByteArrayLiteral("dict")) == nullptr &&
        profile->urlSchemeHandler(QByteArrayLiteral("reader")) == nullptr;
}

QPoint center(QQuickItem* item) {
    return item->mapToScene(item->boundingRect().center()).toPoint();
}

void click(QQuickWindow* window, QQuickItem* item) {
    QVERIFY(item != nullptr);
    QVERIFY(item->isVisible());
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center(item));
}

// A SourceListRow: a title, a symbol and a clicked signal.
QQuickItem* row_titled(QQuickItem* item, const QString& title) {
    if (item->property("title").toString() == title && item->property("symbol").isValid() &&
        item->metaObject()->indexOfSignal("clicked()") >= 0) {
        return item;
    }
    for (QQuickItem* child : item->childItems()) {
        if (QQuickItem* found = row_titled(child, title)) {
            return found;
        }
    }
    return nullptr;
}

QQuickItem* sidebar_row(QQuickWindow* window, const QString& title) {
    return row_titled(window->contentItem(), title);
}

QQuickWindow* child_window(QQuickWindow* main, const QString& name) {
    return main->findChild<QQuickWindow*>(name);
}

bool write_probe_config(const std::filesystem::path& directory) {
    QFile file(QString::fromStdString((directory / "dictionary_config.json").string()));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    const QByteArray bytes =
        R"({"termDictionaries":[{"fileName":"Probe","isEnabled":true,"order":0}],"frequencyDictionaries":[],"pitchDictionaries":[]})";
    return file.write(bytes) == bytes.size();
}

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

    void first_frame_comes_before_the_web_engine();
    void a_book_opens_and_looks_up_a_word_data();
    void a_book_opens_and_looks_up_a_word();
    void a_video_opens_and_looks_up_a_subtitle_word_data();
    void a_video_opens_and_looks_up_a_subtitle_word();
    void the_dictionary_page_searches_data();
    void the_dictionary_page_searches();

   private:
    // Creates the shell; before the warm-up it never warms up on its own,
    // after it the test waits until both deferred windows exist.
    QQuickWindow* open_shell(bool warmed);
    QVariant run_js(QQuickItem* web, const QString& script);

    QString video_;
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
         {"term_bank_1.json",
          QByteArray(R"([["学校","がっこう","","",0,["school"],1,""],)"
                     R"(["星","ほし","","n",0,["star"],2,""],)"
                     R"(["school","","","",0,["a place to learn"],3,""]])")}});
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

    const QString source = QString::fromStdString((root / "Videos").string());
    QVERIFY(QDir().mkpath(source));
    video_ = source + QStringLiteral("/Alpha.mkv");
    QFile file(video_);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("x");
    file.close();
    niratan::video::LibraryStore store(root / "video_library.json");
    const auto added = store.add_source(std::filesystem::path(source.toStdString()));
    store.scan_source(added.id);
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

QQuickWindow* FlowStartupTest::open_shell(bool warmed) {
    engine_ = std::make_unique<QQmlEngine>();
    QJSEngine::setObjectOwnership(&js_, QJSEngine::CppOwnership);
    engine_->globalObject().setProperty(QStringLiteral("startupTestReceiver"),
                                        engine_->newQObject(&js_));
    QQmlComponent component(engine_.get());
    component.loadFromModule(QStringLiteral("Niratan"), QStringLiteral("MainWindow"));
    QVariantMap properties;
    if (!warmed) {
        properties.insert(QStringLiteral("webWarmUpStarted"), true);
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

// The first frame shows no web view and leaves the profile without handlers;
// the warm-up after it installs them and creates both hidden windows with
// their web views.
void FlowStartupTest::first_frame_comes_before_the_web_engine() {
    engine_ = std::make_unique<QQmlEngine>();
    QQmlComponent component(engine_.get());
    component.loadFromModule(QStringLiteral("Niratan"), QStringLiteral("MainWindow"));
    shell_.reset(component.create());
    auto* window = qobject_cast<QQuickWindow*>(shell_.get());
    QVERIFY2(window != nullptr, qPrintable(component.errorString()));

    QCOMPARE(web_view_count(), 0);
    QVERIFY(child_window(window, "readerWindow") == nullptr);
    QVERIFY(child_window(window, "videoWindow") == nullptr);
    QObject* setup = engine_->singletonInstance<QObject*>(QStringLiteral("Niratan"),
                                                          QStringLiteral("WebProfileSetup"));
    QVERIFY2(setup != nullptr, "no web profile set-up type");
    QVERIFY(!setup->property("ready").toBool());
    QVERIFY(no_handler_installed());

    // The offscreen scene graph swaps on the GUI thread, so the state at the
    // first frame is read as it is swapped, before anything queued after it.
    int frames = 0;
    bool gui_thread = false;
    int views_at_first_frame = -1;
    bool ready_at_first_frame = true;
    connect(
        window, &QQuickWindow::frameSwapped, this,
        [&] {
            if (frames++ > 0) {
                return;
            }
            gui_thread = QThread::currentThread() == qApp->thread();
            views_at_first_frame = web_view_count();
            ready_at_first_frame = setup->property("ready").toBool() || !no_handler_installed();
        },
        Qt::DirectConnection);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    QTRY_VERIFY(frames > 0);
    QVERIFY(gui_thread);
    QCOMPARE(views_at_first_frame, 0);
    QVERIFY(!ready_at_first_frame);

    QTRY_VERIFY_WITH_TIMEOUT(setup->property("ready").toBool(), 20000);
    QVERIFY(handlers_installed());
    QQuickWindow* reader = nullptr;
    QQuickWindow* video = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT((reader = child_window(window, "readerWindow")) != nullptr, 20000);
    QTRY_VERIFY_WITH_TIMEOUT((video = child_window(window, "videoWindow")) != nullptr, 20000);
    QVERIFY(!reader->isVisible());
    QVERIFY(!video->isVisible());
    // The chapter and the reader lookup; the video lookup.
    QVERIFY(web_view_count(reader) >= 2);
    QVERIFY(web_view_count(video) >= 1);
    QCOMPARE(reader->transientParent(), window);
    QCOMPARE(video->transientParent(), window);
    QVERIFY2(g_warnings.isEmpty(), qPrintable(g_warnings.join(QLatin1Char('\n'))));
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
        QVERIFY(QMetaObject::invokeMethod(window, "warmUpProfile"));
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

void FlowStartupTest::a_video_opens_and_looks_up_a_subtitle_word_data() {
    QTest::addColumn<bool>("warmed");
    QTest::newRow("before the warm-up") << false;
    QTest::newRow("after the warm-up") << true;
}

void FlowStartupTest::a_video_opens_and_looks_up_a_subtitle_word() {
    QFETCH(bool, warmed);
    QQuickWindow* window = open_shell(warmed);
    QVERIFY(window != nullptr);
    QQuickWindow* warmed_video = child_window(window, "videoWindow");
    if (warmed) {
        QVERIFY(warmed_video != nullptr);
    } else {
        QVERIFY(warmed_video == nullptr);
        QCOMPARE(web_view_count(), 0);
    }

    QQuickItem* section = sidebar_row(window, QStringLiteral("Video"));
    click(window, section);
    QQuickItem* card = nullptr;
    QTRY_VERIFY((card = named(window, QStringLiteral("videoCard"))) != nullptr &&
                card->isVisible() && card->width() > 0);
    QTRY_COMPARE(card->property("rowID").toString(), video_);
    click(window, card);

    QQuickWindow* video = child_window(window, "videoWindow");
    QVERIFY2(video != nullptr, "the first click did not open the video window");
    if (warmed) {
        QCOMPARE(video, warmed_video);
    }
    QTRY_VERIFY(video->isVisible());
    QVERIFY(QTest::qWaitForWindowExposed(video));
    // VideoWindowGeometry.defaultSize and defaultVideoWindowFrame, whichever
    // created the window: the default frame scaled to the screen and centred,
    // as tst_video_window's video_window_geometry_follows_swift checks.
    const QRect available = QGuiApplication::primaryScreen()->availableGeometry();
    const double scale =
        std::min({1.0, double(available.width()) / 1132.0, double(available.height()) / 637.0});
    QTRY_VERIFY(std::abs(video->width() - 1132.0 * scale) <= 1.0);
    QTRY_VERIFY(std::abs(video->height() - 637.0 * scale) <= 1.0);
    const QPointF screen_center = QRectF(available).center();
    // Allow the offscreen frame origin offset and rounding to whole pixels.
    constexpr double center_tolerance = 2.5;
    QTRY_VERIFY(std::abs(video->position().x() + video->width() / 2.0 - screen_center.x()) <=
                center_tolerance);
    QTRY_VERIFY(std::abs(video->position().y() + video->height() / 2.0 - screen_center.y()) <=
                center_tolerance);
    QQuickItem* player = named(video, QStringLiteral("videoPlayerPage"));
    QVERIFY(player != nullptr);
    QTRY_COMPARE(player->property("videoFile").toUrl(), QUrl::fromLocalFile(video_));

    QQuickItem* mpv = find_type(video->contentItem(), QLatin1StringView("MpvItem"));
    QVERIFY(mpv != nullptr);
    QObject* lookup = nullptr;
    for (QObject* object : video->findChildren<QObject*>()) {
        if (object->inherits("niratan::viewmodels::PlayerLookupViewModel")) {
            lookup = object;
        }
    }
    QVERIFY(lookup != nullptr);
    // The engine reports a loaded subtitle document; the lookup model then
    // places the cue at the playback time, as tst_video_subtitle_click does.
    const QUrl subtitle = QUrl::fromLocalFile(QFileInfo(video_).dir().filePath("Alpha.ja.srt"));
    QVERIFY(QMetaObject::invokeMethod(
        mpv, "subtitleDocumentChanged", Q_ARG(QUrl, subtitle),
        Q_ARG(QByteArray, QByteArray("1\n00:00:00,000 --> 00:00:10,000\n星を見る\n")),
        Q_ARG(bool, true)));
    QVERIFY(QMetaObject::invokeMethod(lookup, "updatePlayback", Q_ARG(double, 1.0),
                                      Q_ARG(double, 0.0)));
    QQuickItem* row = nullptr;
    QTRY_VERIFY((row = find_type(video->contentItem(), QLatin1StringView("VideoSubtitleText")),
                 row != nullptr && row->isVisible() && row->height() > 0));
    QVariant rect;
    QVERIFY(QMetaObject::invokeMethod(row, "characterRect", Q_RETURN_ARG(QVariant, rect),
                                      Q_ARG(QVariant, 0)));
    QTest::mouseClick(video, Qt::LeftButton, {},
                      row->mapToScene(rect.toRectF().center()).toPoint());
    QTRY_VERIFY2(lookup->property("hasPopup").toBool(), "the click did not open the lookup");
    QVERIFY(handlers_installed());

    // The warm-up that follows a first use keeps the playing video and adds
    // the hidden reader window.
    if (!warmed) {
        QVERIFY(QMetaObject::invokeMethod(window, "warmUpProfile"));
        QTRY_VERIFY_WITH_TIMEOUT(child_window(window, "readerWindow") != nullptr, 20000);
        QCOMPARE(child_window(window, "videoWindow"), video);
        QCOMPARE(window->findChildren<QQuickWindow*>(QStringLiteral("videoWindow")).size(), 1);
        QVERIFY(video->isVisible());
        QVERIFY(lookup->property("hasPopup").toBool());
        QVERIFY(!child_window(window, "readerWindow")->isVisible());
        QCOMPARE(window->property("readerCloses").toInt(), 0);
    }

    video->close();
    QTRY_VERIFY(!video->isVisible());
    QVERIFY2(g_warnings.isEmpty(), qPrintable(g_warnings.join(QLatin1Char('\n'))));
}

void FlowStartupTest::the_dictionary_page_searches_data() {
    QTest::addColumn<bool>("warmed");
    QTest::newRow("before the warm-up") << false;
    QTest::newRow("after the warm-up") << true;
}

void FlowStartupTest::the_dictionary_page_searches() {
    QFETCH(bool, warmed);
    QQuickWindow* window = open_shell(warmed);
    QVERIFY(window != nullptr);
    if (!warmed) {
        QCOMPARE(web_view_count(), 0);
    }

    click(window, sidebar_row(window, QStringLiteral("Dictionary")));
    QQuickItem* field = nullptr;
    QTRY_VERIFY((field = named(window, QStringLiteral("field"))) != nullptr && field->isVisible());
    QObject* model = nullptr;
    QTRY_VERIFY((model = window->findChild<QObject*>(QStringLiteral("popupModel"))) != nullptr);
    QVERIFY(handlers_installed());

    click(window, field);
    QTRY_VERIFY(field->hasActiveFocus());
    for (const char character : QByteArrayLiteral("school")) {
        QTest::keyClick(window, character);
    }
    QCOMPARE(field->property("text").toString(), QStringLiteral("school"));
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_VERIFY(model->property("hasResults").toBool());
    QQuickItem* results = named(window, QStringLiteral("results"));
    QVERIFY(results != nullptr);
    QTRY_COMPARE(results->property("url").toUrl().scheme(), QStringLiteral("popup"));
    QTRY_VERIFY_WITH_TIMEOUT(run_js(results, QStringLiteral("document.body.innerText"))
                                 .toString()
                                 .contains(QStringLiteral("a place to learn")),
                             10000);
    QVERIFY2(g_warnings.isEmpty(), qPrintable(g_warnings.join(QLatin1Char('\n'))));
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
    std::setlocale(LC_NUMERIC, "C");
    QGuiApplication::setApplicationName(QStringLiteral("NiratanTest"));
    QGuiApplication::setOrganizationName(QStringLiteral("niratan"));
    QGuiApplication::setQuitOnLastWindowClosed(false);
    QQuickStyle::setStyle(QStringLiteral("NiratanStyle"));
    FlowStartupTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_flow_startup.moc"
