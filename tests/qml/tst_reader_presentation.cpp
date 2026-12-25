// SPDX-License-Identifier: GPL-3.0-or-later
//
// The opened reader page: the web view, its info overlays, bottom controls and
// side panels (Go to, Appearance, Statistics, Sasayaki, Gallery).
//
// The registered ReaderPage is created inside a window around a book imported
// into a temporary data root (two chapters of ten and eleven characters, the
// first showing one image), with a one-entry dictionary for the lookup case
// and a silent WAV for Sasayaki playback. The web view never loads the chapter
// (no reader:// handler is installed), so the test answers each restore
// itself, as the page's script would, and sends the bridge messages the script
// sends.
//
// The page exposes, by objectName or property:
// - page: `focusMode` (bool), `activeTool` ("", "goTo", "appearance",
//   "statistics", "sasayaki", "gallery"), `statisticsContextActive`.
// - readerWeb: the chapter WebEngineView. readerLookupSurface: the lookup.
//   Its card exposes radius and border; with the action bar on it holds
//   lookupActionBar and one lookupCloseButton, and a cue adds
//   lookupSasayakiControls with lookupSasayakiReplay, lookupSasayakiPlayback
//   and lookupSasayakiJump.
// - readerTopInfo holding readerTopTitle and readerTopProgress (Text).
// - readerBottomControls holding readerBottomInfo (readerStatisticsLine,
//   readerBottomProgress), the history capsules readerBackButton and
//   readerForwardButton, and the IconButtons readerTrackingButton,
//   readerPlaybackButton, readerGoToButton, readerAppearanceButton,
//   readerStatisticsButton, readerGalleryButton, readerSasayakiButton.
// - readerLeadingPanel and readerTrailingPanel: the side panels (Rectangles).
//   Inside a panel: inspectorTitle (Text), inspectorCloseButton (IconButton),
//   inspectorTab items (`text`, `icon`, `selected`, signal `clicked`).
// - Go to: goToCover, goToTitle, goToPosition, goToJumpButton,
//   goToChapterRow (`selected`, signal `clicked`), goToSearchField
//   (TextField), goToSearchRow and goToHighlightRow (signal `clicked`; a
//   highlight row's right click opens a menu with a Delete item); the
//   dialogs goToJumpDialog with goToJumpField.
// - Appearance: the full settings form (objectName "settings-appearance")
//   below inspectorTitle, with the Theme, Text, Layout, Display and Popup
//   cards and their rows. Statistics: statTile (Rectangle). Sasayaki:
//   sasayakiInspector, sasayakiPlaybackHeader, sasayakiSettingsContent.
// - readerGallery: the gallery overlay, with galleryThumbnail items and
//   galleryPreview holding galleryPrevious and galleryNext.

#include "views/dictionary/audio_scheme_handler.h"
#include "views/reader/reader_scheme_handler.h"
#include "models/profiles/reader_settings.h"
#include "services/anki/anki_config.h"
#include "services/books/book_storage.h"
#include "services/dictionary/dictionary_store.h"
#include "services/profiles/profile_repository.h"
#include "services/settings/settings_store.h"
#include "services/storage/app_paths.h"
#include "viewmodels/reader/reader_view_model.h"
#include "viewmodels/sasayaki/sasayaki_view_model.h"

#include <QDesktopServices>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QJSValue>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMediaPlayer>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QMouseEvent>
#include <QPointingDevice>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>
#include <QVariantMap>
#include <QWebEngineProfile>
#include <QWheelEvent>
#include <QTest>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <zip.h>

#include <algorithm>
#include <clocale>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "anki_stub.h"
#include "data_root.h"
#include "epub_fixture.h"
#include "yomitan_fixture.h"
#include "../support/click_ready.h"
#include "../support/quick_items.h"
#include "../support/reader_import.h"
#include "../support/qml_test_app.h"
#include "../support/title_strip.h"

using niratan::test::AnkiStub;
using niratan::viewmodels::ReaderViewModel;
using niratan::viewmodels::SasayakiViewModel;

namespace {

const QString kWord = QStringLiteral("学校");

// A 1x1 RGBA PNG.
const QByteArray kPixel =
    QByteArray::fromHex("89504e470d0a1a0a0000000d49484452000000010000000108060000001f15c489"
                        "0000000d49444154789c63f8cfc0f01f00050001ff89993d1d0000000049454e44"
                        "ae426082");

// Two chapters of ten and eleven readable characters; the first also shows
// one manifested image, which the gallery lists.
bool write_book(const std::filesystem::path& path) {
    int error = 0;
    zip_t* archive = zip_open(path.c_str(), ZIP_CREATE | ZIP_TRUNCATE, &error);
    if (archive == nullptr) {
        return false;
    }
    const std::string opf =
        R"XML(<package xmlns="http://www.idpf.org/2007/opf" version="3.0">
    <metadata xmlns:dc="http://purl.org/dc/elements/1.1/">
        <dc:title>読書の本</dc:title>
    </metadata>
    <manifest>
        <item id="first" href="first.xhtml" media-type="application/xhtml+xml"/>
        <item id="second" href="second.xhtml" media-type="application/xhtml+xml"/>
        <item id="pixel" href="pixel.png" media-type="image/png"/>
        <item id="nav" href="nav.xhtml" media-type="application/xhtml+xml" properties="nav"/>
    </manifest>
    <spine>
        <itemref idref="first"/>
        <itemref idref="second"/>
    </spine>
</package>
)XML";
    const std::vector<std::pair<std::string, std::string>> entries{
        {"mimetype", "application/epub+zip"},
        {"META-INF/container.xml",
         R"XML(<container xmlns="urn:oasis:names:tc:opendocument:xmlns:container" version="1.0">
    <rootfiles>
        <rootfile full-path="book.opf" media-type="application/oebps-package+xml"/>
    </rootfiles>
</container>
)XML"},
        {"book.opf", opf},
        {"nav.xhtml",
         R"XML(<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops">
<body><nav epub:type="toc"><ol>
    <li><a href="first.xhtml">First Chapter</a></li>
    <li><a href="second.xhtml">Second Chapter</a></li>
</ol></nav></body>
</html>)XML"},
        {"first.xhtml",
         "<html><body><p>あいうえおかきくけこ</p><img src=\"pixel.png\"/></body></html>"},
        {"second.xhtml", "<html><body><p>さしすせそたちつあしす</p></body></html>"},
        {"pixel.png", kPixel.toStdString()},
    };
    for (const auto& [name, bytes] : entries) {
        zip_source_t* source = zip_source_buffer(archive, bytes.data(), bytes.size(), 0);
        if (source == nullptr || zip_file_add(archive, name.c_str(), source, 0) < 0) {
            if (source != nullptr) {
                zip_source_free(source);
            }
            zip_discard(archive);
            return false;
        }
    }
    if (zip_close(archive) < 0) {
        zip_discard(archive);
        return false;
    }
    return true;
}

// Two chapters; the first puts an anchor after several screens of vertical
// text, so a same-spine link reaches a nonzero progress. The second is short
// enough to load without an anchor.
bool write_link_book(const std::filesystem::path& path) {
    int error = 0;
    zip_t* archive = zip_open(path.c_str(), ZIP_CREATE | ZIP_TRUNCATE, &error);
    if (archive == nullptr) {
        return false;
    }
    const std::string opf =
        R"XML(<package xmlns="http://www.idpf.org/2007/opf" version="3.0">
    <metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:title>History Links</dc:title></metadata>
    <manifest>
        <item id="first" href="chapter.xhtml" media-type="application/xhtml+xml"/>
        <item id="second" href="second.xhtml" media-type="application/xhtml+xml"/>
        <item id="nav" href="nav.xhtml" media-type="application/xhtml+xml" properties="nav"/>
    </manifest>
    <spine><itemref idref="first"/><itemref idref="second"/></spine>
</package>
)XML";
    const std::string nav =
        R"XML(<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops">
<body><nav epub:type="toc"><ol>
<li><a href="chapter.xhtml">Deep</a></li>
<li><a href="second.xhtml">Second</a></li>
</ol></nav></body></html>)XML";
    // XHTML permits an empty external script; HTML would swallow the chapter
    // and the injected reader up to the next script end tag.
    std::string first = "<html xmlns=\"http://www.w3.org/1999/xhtml\">"
                        "<head><title>章</title><script src=\"publisher.js\"/></head>"
                        "<body><p id=\"links\">"
                        "<a id=\"link-target\" href=\"reader://book/chapter.xhtml#target\">one</a>"
                        "<a id=\"link-plain\" href=\"reader://book/chapter.xhtml\">two</a>"
                        "<a id=\"link-empty\" href=\"reader://book/chapter.xhtml#\">three</a>"
                        "</p>";
    for (int paragraph = 0; paragraph < 24; ++paragraph) {
        first += "<p>";
        for (int column = 0; column < 120; ++column) {
            first += "あ";
        }
        first += "</p>";
    }
    first += "<p id=\"target\">到達点</p></body></html>";
    const std::vector<std::pair<std::string, std::string>> entries{
        {"mimetype", "application/epub+zip"},
        {"META-INF/container.xml",
         R"XML(<container xmlns="urn:oasis:names:tc:opendocument:xmlns:container" version="1.0">
    <rootfiles>
        <rootfile full-path="book.opf" media-type="application/oebps-package+xml"/>
    </rootfiles>
</container>
)XML"},
        {"book.opf", opf},
        {"nav.xhtml", nav},
        {"chapter.xhtml", first},
        {"second.xhtml", "<html><body><p>二章</p></body></html>"},
    };
    for (const auto& [name, bytes] : entries) {
        zip_source_t* source = zip_source_buffer(archive, bytes.data(), bytes.size(), 0);
        if (source == nullptr || zip_file_add(archive, name.c_str(), source, 0) < 0) {
            if (source != nullptr) {
                zip_source_free(source);
            }
            zip_discard(archive);
            return false;
        }
    }
    if (zip_close(archive) < 0) {
        zip_discard(archive);
        return false;
    }
    return true;
}

// 8 kHz mono 8-bit PCM silence, long enough to stay playing during a test.
bool write_silent_wav(const QString& path, int seconds) {
    const quint32 samples = 8000u * static_cast<quint32>(seconds);
    QByteArray bytes;
    const auto put32 = [&bytes](quint32 value) {
        for (int shift = 0; shift < 32; shift += 8) {
            bytes.append(static_cast<char>((value >> shift) & 0xff));
        }
    };
    const auto put16 = [&bytes](quint16 value) {
        bytes.append(static_cast<char>(value & 0xff));
        bytes.append(static_cast<char>(value >> 8));
    };
    bytes.append("RIFF");
    put32(36 + samples);
    bytes.append("WAVEfmt ");
    put32(16);
    put16(1);
    put16(1);
    put32(8000);
    put32(8000);
    put16(1);
    put16(8);
    bytes.append("data");
    put32(samples);
    bytes.append(QByteArray(static_cast<qsizetype>(samples), static_cast<char>(0x80)));
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
        file.write(bytes) == bytes.size();
}

QString revision(const ReaderViewModel& reader) {
    return QUrlQuery(QUrl(reader.chapter_url())).queryItemValue(QStringLiteral("v"));
}

void send(ReaderViewModel& reader, const QString& name, const QJsonObject& data) {
    reader.message(name, QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)));
}

void complete_restore(ReaderViewModel& reader) {
    send(reader, QStringLiteral("restoreCompleted"), {{"token", revision(reader)}});
}

bool write_global_settings(bool statistics, bool sasayaki) {
    const auto root = niratan::storage::data_root();
    std::error_code error;
    std::filesystem::create_directories(root, error);
    const QJsonObject settings{
        {"enableStatistics", statistics}, {"statisticsAutostartMode", "Off"},
        {"statisticsResetTime", 0},       {"statisticsResetTimeMigratedToMinutes", true},
        {"enableSasayaki", sasayaki},
    };
    QFile file(QString::fromStdString((root / "settings.json").string()));
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
        file.write(QJsonDocument(settings).toJson()) > 0;
}

bool install_dictionary(const std::filesystem::path& root) {
    const auto zip = root / "reader_dictionary.zip";
    try {
        niratan::test::write_stored_zip(
            zip,
            {{"index.json", niratan::test::minimal_index(QStringLiteral("Reader"))},
             {"term_bank_1.json",
              QByteArrayLiteral(
                  R"([["学校","がっこう","","",0,["school","生徒の学ぶ場所"],1,""],["生徒","せいと","","",0,["student"],2,""],["場所","ばしょ","","",0,["place"],3,""]])")}});
    } catch (const std::exception&) {
        return false;
    }
    return niratan::dictionary::DictionaryStore(niratan::storage::dictionaries_root())
        .import_zip(zip)
        .ok;
}

niratan::profiles::ReaderProfileSettings base_settings() {
    auto settings = niratan::profiles::default_reader_settings();
    settings.continuous_mode = false;
    settings.show_title = true;
    settings.show_progress = true;
    settings.show_chapter_progress = true;
    settings.progress_count = "Characters";
    settings.show_percentage = true;
    settings.show_progress_top = true;
    settings.show_reading_speed = true;
    settings.show_reading_time = true;
    settings.show_statistics_toggle = true;
    settings.show_sasayaki_toggle = true;
    return settings;
}

using niratan::test::item_named;
using niratan::test::items_named;
using niratan::test::shown;

QList<QQuickItem*> shown_named(QQuickItem* root, const QString& name) {
    QList<QQuickItem*> result;
    for (QQuickItem* item : items_named(root, name)) {
        if (shown(item)) {
            result.append(item);
        }
    }
    std::sort(result.begin(), result.end(), [](QQuickItem* a, QQuickItem* b) {
        return a->mapToScene(QPointF()).x() < b->mapToScene(QPointF()).x();
    });
    return result;
}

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

QStringList shown_texts(QQuickItem* item) {
    QStringList texts;
    if (!shown(item)) {
        return texts;
    }
    const QVariant text = item->property("text");
    if (text.isValid() && !text.toString().isEmpty()) {
        texts.append(text.toString());
    }
    for (QQuickItem* child : item->childItems()) {
        texts += shown_texts(child);
    }
    return texts;
}

}  // namespace

// Receives the value of a WebEngine runJavaScript callback.
class JsResultReceiver : public QObject {
    Q_OBJECT

   public:
    int request_id = 0;
    QVariant value;

    Q_INVOKABLE void receive(int id, const QVariant& result) {
        if (id == request_id) {
            value = result;
        }
    }
};

class ReaderPresentationTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void init();
    void cleanup();

    void play_cue_from_its_own_start();
    void go_to_highlight_jumps_and_deletes();
    void statistics_panel_keeps_the_tracking_context();
    void reading_progress_ignores_script_and_style_data();
    void reading_progress_ignores_script_and_style();
    void backward_wheel_restores_last_page_data();
    void backward_wheel_restores_last_page();
    void the_back_button_keeps_the_chapter();
    void history_link_wiring();
    void a_nested_step_keeps_the_root_cue_controls();
    void links_open_their_target_and_keep_the_book_data();
    void links_open_their_target_and_keep_the_book();
    void a_note_link_jumps_within_the_open_chapter_data();
    void a_note_link_jumps_within_the_open_chapter();
    void a_closed_tool_gives_the_keyboard_back_data();
    void a_closed_tool_gives_the_keyboard_back();
    void escape_closes_the_topmost_surface();
    void the_gallery_scrolls_beneath_the_window_buttons();
    void tab_stays_in_the_gallery();
    void a_looked_up_word_is_marked_until_the_card_closes();
    void turning_past_the_last_page_finishes_the_book();
    void closing_the_window_pauses_the_audiobook();
    void the_context_menu_acts_on_selected_text_only();
    void go_to_reopens_on_its_last_tab_and_search();
    void a_continuous_book_reads_through_its_chapters_data();
    void a_continuous_book_reads_through_its_chapters();
    void the_wheel_saves_its_place_and_the_end_data();
    void the_wheel_saves_its_place_and_the_end();
    void the_title_strip_moves_the_window_over_every_tool_data();
    void the_title_strip_moves_the_window_over_every_tool();
    void a_drag_without_a_release_leaves_the_next_press_alone();

   private:
    // Shows the shared image book in a real reader window; its chapter never loads.
    void open_image_book_window();

    // Opens a book of these two chapters in a real reader window with the
    // reader:// handler installed; cleanup() closes it. `page_` is its page. The
    // book holds `pictures` image files, 0.png on.
    void open_book_window(const QString& first, const QString& second, bool vertical = true,
                          int pictures = 0);
    void click_in_window(QPointF point, Qt::MouseButton button = Qt::LeftButton);
    void click_in_window(QQuickItem* item);
    // The centre of the first box `expression` (a Range or an Element) has in
    // the chapter, in window coordinates.
    QPointF chapter_point(const QString& expression);
    // A key as the platform delivers it, with its text: a web view only takes
    // Escape as its own when the event carries the control character.
    void press(Qt::Key key, const QString& text = {});
    // How far the chapter is scrolled along its pages.
    int chapter_scroll();
    void space_turns_the_page();
    void wheel(int notches);
    // A click beside the text, whose hidden controls come back with a key.
    void give_the_chapter_the_keyboard();
    // Opens a book, looks up its first word with a click and gives the card
    // the keyboard with a click in its document.
    void open_word_card();
    void look_up_the_word();
    bool apply_settings(const niratan::profiles::ReaderProfileSettings& settings);
    bool create_page(int width, int height);
    QQuickItem* find(const char* name) const;
    void click(QQuickItem* item);
    void click_at(QPointF point);
    bool open_tool(const char* button, const char* tool);
    QQuickItem* open_panel(const char* name) const;
    void open_lookup();
    QList<QQuickItem*> popup_stack() const;
    QQuickItem* popup_web(QQuickItem* surface) const;
    QVariant popup_js(QQuickItem* web, const QString& script);
    bool popup_word_rect(QQuickItem* surface, const QString& selector, const QString& text,
                         QRectF* rect);
    bool click_popup_word(QQuickItem* surface, const QString& text, QRectF* rect = nullptr);
    QString shown_expression(QQuickItem* surface);
    void load_matched_audio(SasayakiViewModel*& player);
    QVariant run_reader_javascript(QQuickItem* web, const QString& script);
    // Opens the book at source in a real ReaderWindow; the caller installs the
    // reader:// handler and keeps it alive for the window's lifetime. An empty
    // source shows the book already open.
    QQuickWindow* open_reader_window(QQmlApplicationEngine& engine,
                                     const std::filesystem::path& source);

    niratan::test::TempDataRoot data_root_;
    ReaderViewModel* reader_ = nullptr;
    QString folder_;
    QQmlEngine engine_;
    std::unique_ptr<QQuickWindow> window_;
    std::unique_ptr<QObject> object_;
    QQuickItem* page_ = nullptr;
    std::optional<niratan::profiles::ReaderProfileSettings> saved_;
    JsResultReceiver js_receiver_;
    std::unique_ptr<niratan::ui::ReaderSchemeHandler> book_handler_;
    std::unique_ptr<QQmlApplicationEngine> book_engine_;
    QQuickWindow* book_window_ = nullptr;
    QQuickItem* book_web_ = nullptr;
};

void ReaderPresentationTest::initTestCase() {
    QVERIFY(data_root_.isValid());
    QVERIFY(write_global_settings(true, true));
    reader_ = ReaderViewModel::instance(0);
    QVERIFY(apply_settings(base_settings()));
    QVERIFY(install_dictionary(std::filesystem::path(data_root_.path().toStdString())));

    const QString source = data_root_.path() + QStringLiteral("/reader.epub");
    QVERIFY(write_book(source.toStdString()));
    QVERIFY(niratan::test::import_and_open(*reader_, QUrl::fromLocalFile(source)));
    folder_ = reader_->book_folder();
    QVERIFY(!folder_.isEmpty());
    complete_restore(*reader_);
}

void ReaderPresentationTest::init() {
    QVERIFY(reader_->has_book());
    QVERIFY(apply_settings(base_settings()));
    if (reader_->chapter_index() != 0) {
        reader_->jumpToCharacter(0);
    }
    if (reader_->restoring()) {
        complete_restore(*reader_);
    }
    QVERIFY(create_page(1100, 760));
}

void ReaderPresentationTest::cleanup() {
    if (book_window_ != nullptr) {
        book_window_->close();
    }
    book_web_ = nullptr;
    book_window_ = nullptr;
    book_engine_.reset();
    if (book_handler_) {
        QWebEngineProfile::defaultProfile()->removeUrlSchemeHandler(book_handler_.get());
        book_handler_.reset();
    }
    object_.reset();
    window_.reset();
    page_ = nullptr;
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    // A test that opened audio or matched subtitles leaves sidecars in the
    // book folder; later pages must not restore them.
    const QString book_dir = QString::fromStdString(niratan::storage::data_root().string()) +
        QStringLiteral("/Books/") + folder_;
    QFile::remove(book_dir + QStringLiteral("/sasayaki_playback.json"));
    QFile::remove(book_dir + QStringLiteral("/sasayaki_match.json"));
    if (reader_->tracking()) {
        reader_->toggleTracking();
    }
    // A slot that opened another book leaves the shared image book reopened.
    if (reader_->book_folder() != folder_) {
        reader_->closeBook();
        QVERIFY(reader_->openBook(folder_));
        complete_restore(*reader_);
    }
}

bool ReaderPresentationTest::apply_settings(
    const niratan::profiles::ReaderProfileSettings& settings) {
    auto store = niratan::settings::SettingsStore::create();
    if (!store) {
        return false;
    }
    const bool live = reader_ != nullptr && reader_->has_book() && saved_ != settings;
    saved_ = settings;
    QSignalSpy changed(reader_, &ReaderViewModel::settingsChanged);
    if (store->save_active_reader(settings) != niratan::settings::StoreError::none) {
        return false;
    }
    if (live && !changed.wait(5000)) {
        return false;
    }
    if (reader_ != nullptr && reader_->restoring()) {
        complete_restore(*reader_);
    }
    return true;
}

bool ReaderPresentationTest::create_page(int width, int height) {
    window_ = std::make_unique<QQuickWindow>();
    window_->resize(width, height);
    QQmlComponent component(
        &engine_, QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/pages/ReaderPage.qml")));
    if (component.isError()) {
        qWarning() << component.errors();
        return false;
    }
    object_.reset(component.beginCreate(engine_.rootContext()));
    page_ = qobject_cast<QQuickItem*>(object_.get());
    if (page_ == nullptr) {
        return false;
    }
    page_->setParentItem(window_->contentItem());
    page_->setSize(QSizeF(width, height));
    component.completeCreate();
    window_->show();
    if (!QTest::qWaitForWindowExposed(window_.get())) {
        return false;
    }
    if (reader_->restoring()) {
        complete_restore(*reader_);
    }
    return true;
}

QQuickItem* ReaderPresentationTest::find(const char* name) const {
    return item_named(page_, QString::fromLatin1(name));
}

void ReaderPresentationTest::click(QQuickItem* item) {
    QVERIFY(item != nullptr);
    click_at(item->mapToScene(QPointF(item->width() / 2, item->height() / 2)));
}

void ReaderPresentationTest::click_at(QPointF point) {
    QTest::mouseClick(window_.get(), Qt::LeftButton, Qt::NoModifier, point.toPoint());
}

bool ReaderPresentationTest::open_tool(const char* button, const char* tool) {
    QQuickItem* control = find(button);
    if (!shown(control)) {
        qWarning("%s is not shown", button);
        return false;
    }
    click_at(control->mapToScene(QPointF(control->width() / 2, control->height() / 2)));
    return QTest::qWaitFor([&] {
        if (page_->property("activeTool").toString() != QString::fromLatin1(tool)) {
            return false;
        }
        for (const char* name : {"readerLeadingPanel", "readerTrailingPanel"}) {
            const QQuickItem* panel = find(name);
            if (panel == nullptr ||
                panel->opacity() != (panel->property("open").toBool() ? 1 : 0)) {
                return false;
            }
        }
        return true;
    });
}

QQuickItem* ReaderPresentationTest::open_panel(const char* name) const {
    QQuickItem* panel = find(name);
    return shown(panel) ? panel : nullptr;
}

// The page's textSelected message with the fixture dictionary word at
// normalized offset 0, which is the first cue's start.
void ReaderPresentationTest::open_lookup() {
    const QJsonObject selection{
        {"token", revision(*reader_)},
        {"text", kWord},
        {"sentence", kWord},
        {"rect", QJsonObject{{"x", 100}, {"y", 100}, {"width", 30}, {"height", 30}}},
        {"normalizedOffset", 0},
        {"miningContext",
         QJsonObject{{"currentIndex", 0},
                     {"sentences", QJsonArray{QJsonObject{{"id", "0"}, {"text", kWord}}}}}}};
    send(*reader_, QStringLiteral("textSelected"), selection);
    QQuickItem* surface = find("readerLookupSurface");
    QVERIFY(surface != nullptr);
    QTRY_VERIFY(surface->isVisible());
}

// Seeking always completes, so a cue played while the player is paused exactly
// at its start still starts, both with a stop at the cue's end (Replay) and
// without (Jump).
void ReaderPresentationTest::play_cue_from_its_own_start() {
    SasayakiViewModel* player = nullptr;
    load_matched_audio(player);
    QVERIFY(player != nullptr);
    const QVariantMap cue = player->findPopupCue(reader_->chapter_index(), 0);
    QVERIFY2(cue.contains(QStringLiteral("id")), "the fixture cue was not found");
    const QString id = cue.value(QStringLiteral("id")).toString();
    auto* media = player->findChild<QMediaPlayer*>();
    QVERIFY(media != nullptr);

    for (const bool stop : {true, false}) {
        player->seek(1.0);
        QTRY_COMPARE(media->position(), qint64(1000));
        QVERIFY(!player->playing());
        player->playCue(id, stop);
        QTRY_VERIFY2_WITH_TIMEOUT(player->playing(),
                                  qPrintable(QStringLiteral("stop %1").arg(stop)), 5000);
        if (stop) {
            // Replay pauses at the cue's end.
            QTRY_VERIFY_WITH_TIMEOUT(!player->playing(), 5000);
            QVERIFY(player->position() >= 3.0);
        } else {
            // Jump plays on past it.
            QTRY_VERIFY_WITH_TIMEOUT(player->position() > 3.3, 5000);
            QVERIFY(player->playing());
            player->togglePlayback();
            QTRY_VERIFY(!player->playing());
        }
    }
}

// The fixture chapter's ten characters under one cue from 1 s to 3 s of a
// silent 60 s recording, matched for the reader page's Sasayaki player.
void ReaderPresentationTest::load_matched_audio(SasayakiViewModel*& player) {
    const auto players = page_->findChildren<SasayakiViewModel*>();
    for (auto* candidate : players) {
        player = candidate;
    }
    QVERIFY(player != nullptr);
    const QString audio = data_root_.path() + QStringLiteral("/silence.wav");
    QVERIFY(write_silent_wav(audio, 60));
    QVERIFY(player->openAudio(QUrl::fromLocalFile(audio)));
    QTRY_VERIFY(player->has_audio());

    const QString subtitles = data_root_.path() + QStringLiteral("/lookup.srt");
    QFile file(subtitles);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    const QByteArray srt = QByteArrayLiteral("1\n"
                                             "00:00:01,000 --> 00:00:03,000\n"
                                             "あいうえおかきくけこ\n"
                                             "\n");
    QCOMPARE(file.write(srt), srt.size());
    file.close();
    QVERIFY(player->openSubtitles(QUrl::fromLocalFile(subtitles)));
    player->matchSubtitles(200);
    QTRY_VERIFY_WITH_TIMEOUT(!player->matching(), 15000);
    QVERIFY2(player->match_error().isEmpty(), qPrintable(player->match_error()));
    QVERIFY(player->has_match());
}

// The statistics inspector keeps the reader a tracking context; other tools
// and the gallery cover it.
void ReaderPresentationTest::statistics_panel_keeps_the_tracking_context() {
    QVERIFY(page_->property("statisticsContextActive").toBool());
    QVERIFY(open_tool("readerStatisticsButton", "statistics"));
    QQuickItem* panel = open_panel("readerTrailingPanel");
    QVERIFY(panel != nullptr);
    QVERIFY(page_->property("statisticsContextActive").toBool());
    const QList<QQuickItem*> heroes = shown_named(panel, QStringLiteral("sessionHero"));
    QCOMPARE(heroes.size(), qsizetype(1));
    QCOMPARE(heroes.front()->property("radius").toReal(), 16.0);
    const QStringList hero_texts = shown_texts(heroes.front());
    QVERIFY(hero_texts.contains(QStringLiteral("Session")));
    QVERIFY(hero_texts.contains(QStringLiteral("Paused")));
    QVERIFY(hero_texts.contains(QStringLiteral("Reading Speed")));
    QVERIFY(hero_texts.contains(QStringLiteral("Reading Time")));
    const QStringList panel_texts = shown_texts(panel);
    QVERIFY(panel_texts.contains(QStringLiteral("Book Progress")));
    QVERIFY(panel_texts.contains(QStringLiteral("History")));
    QVERIFY(panel_texts.contains(QStringLiteral("Today")));
    QVERIFY(panel_texts.contains(QStringLiteral("All Time")));
    click(item_named(panel, QStringLiteral("inspectorCloseButton")));
    QTRY_COMPARE(page_->property("activeTool").toString(), QString());
    QVERIFY(page_->property("statisticsContextActive").toBool());

    QVERIFY(open_tool("readerGoToButton", "goTo"));
    QVERIFY(!page_->property("statisticsContextActive").toBool());
    // The bottom-trailing buttons lie outside the leading panel.
    QVERIFY(open_tool("readerAppearanceButton", "appearance"));
    QVERIFY(!page_->property("statisticsContextActive").toBool());
    QTest::keyClick(window_.get(), Qt::Key_Escape);
    QTRY_COMPARE(page_->property("activeTool").toString(), QString());
    QVERIFY(page_->property("statisticsContextActive").toBool());
}

// A highlight row shows its trimmed text; choosing it jumps and closes the
// inspector; its Delete context action removes it and keeps the inspector
// open.
void ReaderPresentationTest::go_to_highlight_jumps_and_deletes() {
    reader_->jumpToCharacter(12);
    complete_restore(*reader_);
    QCOMPARE(reader_->chapter_index(), 1);
    QVERIFY(reader_->highlights().isEmpty());
    reader_->addHighlight(reader_->chapter_url(), QStringLiteral("yellow"),
                          QVariantMap{{"start", 2},
                                      {"offset", 2},
                                      {"id", QUuid::createUuid().toString(QUuid::WithoutBraces)},
                                      {"text", QStringLiteral("  しす  ")}});
    QCOMPARE(reader_->highlights().size(), 1);
    reader_->jumpToCharacter(0);
    complete_restore(*reader_);
    QCOMPARE(reader_->chapter_index(), 0);

    QVERIFY(open_tool("readerGoToButton", "goTo"));
    QQuickItem* panel = open_panel("readerLeadingPanel");
    QVERIFY(panel != nullptr);
    QList<QQuickItem*> tabs = shown_named(panel, QStringLiteral("inspectorTab"));
    QCOMPARE(tabs.size(), 3);
    QVERIFY(QMetaObject::invokeMethod(tabs[2], "clicked"));
    QList<QQuickItem*> rows;
    QTRY_VERIFY((rows = shown_named(panel, QStringLiteral("goToHighlightRow"))).size() == 1);
    QTRY_VERIFY(shown_texts(rows.first()).contains(QStringLiteral("しす")));
    const QQuickItem* mark = item_named(rows.first(), QStringLiteral("highlightColor"));
    QVERIFY(mark != nullptr);
    QCOMPARE(mark->property("color").value<QColor>(), QColor(239, 209, 56));
    QVERIFY(QMetaObject::invokeMethod(rows.first(), "clicked"));
    QTRY_COMPARE(page_->property("activeTool").toString(), QString());
    if (reader_->restoring()) {
        complete_restore(*reader_);
    }
    QCOMPARE(reader_->chapter_index(), 1);

    // Not as the second click of a double click where the panel was closed.
    QTRY_VERIFY(niratan::test::click_shield_idle(window_->contentItem()));
    QVERIFY(open_tool("readerGoToButton", "goTo"));
    panel = open_panel("readerLeadingPanel");
    QVERIFY(panel != nullptr);
    tabs = shown_named(panel, QStringLiteral("inspectorTab"));
    QCOMPARE(tabs.size(), 3);
    QVERIFY(QMetaObject::invokeMethod(tabs[2], "clicked"));
    QTRY_VERIFY((rows = shown_named(panel, QStringLiteral("goToHighlightRow"))).size() == 1);
    QQuickItem* row = rows.first();
    QTest::mouseClick(window_.get(), Qt::RightButton, Qt::NoModifier,
                      row->mapToScene(QPointF(row->width() / 2, row->height() / 2)).toPoint());
    QQuickItem* remove = nullptr;
    QTRY_VERIFY((remove = shown_control(window_->contentItem(), "QQuickMenuItem",
                                        QStringLiteral("Delete"))) != nullptr);
    click(remove);
    QTRY_VERIFY(reader_->highlights().isEmpty());
    QCOMPARE(page_->property("activeTool").toString(), QStringLiteral("goTo"));
    QTRY_VERIFY(shown_texts(panel).contains(QStringLiteral("No Highlights")));
}

QVariant ReaderPresentationTest::run_reader_javascript(QQuickItem* web, const QString& script) {
    js_receiver_.value = QVariant();
    const int id = ++js_receiver_.request_id;
    const QJSValue callback = qmlEngine(web)->evaluate(
        QStringLiteral("(function(result) { hoshiTestReceiver.receive(%1, result); })").arg(id));
    if (!QMetaObject::invokeMethod(web, "runJavaScript", Q_ARG(QString, script),
                                   Q_ARG(QJSValue, callback))) {
        return QVariant();
    }
    for (int waited = 0; waited < 5000; waited += 20) {
        QTest::qWait(20);
        if (js_receiver_.value.isValid()) {
            return js_receiver_.value;
        }
    }
    return QVariant();
}

void ReaderPresentationTest::reading_progress_ignores_script_and_style_data() {
    QTest::addColumn<bool>("continuous");
    QTest::addColumn<bool>("touchpad");
    QTest::newRow("paged-mouse") << false << false;
    QTest::newRow("paged-touchpad") << false << true;
    QTest::newRow("continuous-mouse") << true << false;
    QTest::newRow("continuous-touchpad") << true << true;
}

void ReaderPresentationTest::reading_progress_ignores_script_and_style() {
    QFETCH(bool, continuous);
    QFETCH(bool, touchpad);
    QVERIFY(write_global_settings(true, true));
    auto settings = base_settings();
    settings.continuous_mode = continuous;
    settings.vertical_writing = false;
    QVERIFY(apply_settings(settings));

    constexpr int paragraph_count = 32;
    constexpr int paragraph_length = 128;
    std::string chapter =
        "</p><script>/* publisher script */</script><style>/* publisher style */</style>";
    const auto text = QString(paragraph_length, QChar(u'あ')).toStdString();
    for (int index = 0; index < paragraph_count; ++index) {
        chapter += "<p class='prose'>" + text + "</p>";
    }
    chapter += "<p>";
    const auto source = niratan::storage::data_root() / "progress.epub";
    const auto title = std::string("Reading progress ") + QTest::currentDataTag();
    QVERIFY(niratan::test::write_epub(source, title, chapter, "次"));

    auto* profile = QWebEngineProfile::defaultProfile();
    niratan::ui::ReaderSchemeHandler handler;
    handler.set_view_model(reader_);
    profile->installUrlSchemeHandler(QByteArrayLiteral("reader"), &handler);
    const auto remove_handler = qScopeGuard([&] { profile->removeUrlSchemeHandler(&handler); });
    object_.reset();
    window_.reset();
    page_ = nullptr;

    QQmlApplicationEngine window_engine;
    window_engine.loadFromModule(QStringLiteral("Niratan"), QStringLiteral("ReaderWindow"));
    auto* window = qobject_cast<QQuickWindow*>(window_engine.rootObjects().value(0));
    QVERIFY(window != nullptr);
    QVERIFY(niratan::test::import_and_open(
        *reader_, QUrl::fromLocalFile(QString::fromStdString(source.string()))));
    const QString folder = reader_->book_folder();
    window->resize(800, 550);
    window->show();
    window->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(window));
    QTRY_VERIFY(!reader_->restoring());

    auto* web = item_named(window->contentItem(), QStringLiteral("readerWeb"));
    QVERIFY(web != nullptr);
    QQmlEngine::setObjectOwnership(&js_receiver_, QQmlEngine::CppOwnership);
    window_engine.globalObject().setProperty(QStringLiteral("hoshiTestReceiver"),
                                             window_engine.newQObject(&js_receiver_));
    QTRY_COMPARE(
        run_reader_javascript(web, QStringLiteral("document.querySelectorAll('.prose').length"))
            .toInt(),
        paragraph_count);
    const auto body_position = [&] {
        return run_reader_javascript(
                   web,
                   QStringLiteral("Math.round(Math.abs(window.scrollY || window.scrollX || "
                                  "document.body.scrollTop || document.body.scrollLeft))"))
            .toInt();
    };
    reader_->toggleTracking();
    QVERIFY(reader_->tracking());
    QTest::qWait(20);
    const QPointF point(100, 250);
    static const QPointingDevice trackpad(
        QStringLiteral("test touchpad"), 9003, QInputDevice::DeviceType::TouchPad,
        QPointingDevice::PointerType::Finger, QInputDevice::Capability::Position, 1, 0);
    const int delta = continuous ? -720 : -120;
    const auto* device = touchpad ? &trackpad : QPointingDevice::primaryPointingDevice();
    QWheelEvent wheel(point, window->mapToGlobal(point), touchpad ? QPoint(0, delta) : QPoint(),
                      QPoint(0, delta), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false,
                      Qt::MouseEventNotSynthesized, device);
    wheel.setTimestamp(100000);
    QCoreApplication::sendEvent(window, &wheel);
    QTRY_VERIFY(body_position() > 0);
    if (continuous) {
        // The scroll has settled once two reads in a row agree.
        int last_position = -1;
        const auto settled = [&] {
            const int position = body_position();
            return std::exchange(last_position, position) == position;
        };
        QTRY_VERIFY(settled());
    }
    QTRY_VERIFY(reader_->chapter_progress() > 0.0);

    // Each prose paragraph has one readable text node. Count the paragraphs
    // the reader treats as explored without using its walker.
    const int read = paragraph_length *
        run_reader_javascript(
            web,
            QStringLiteral("Array.from(document.querySelectorAll('.prose')).filter(p => {"
                           " const range = document.createRange();"
                           " range.selectNodeContents(p);"
                           " const rect = range.getBoundingClientRect();"
                           " return rect.%1 < 0; }).length")
                .arg(continuous ? QStringLiteral("bottom") : QStringLiteral("left")))
            .toInt();
    QVERIFY(read > 0);
    QTRY_COMPARE(reader_->chapter_progress(),
                 static_cast<double>(read) / (paragraph_count * paragraph_length));
    QCOMPARE(reader_->statistics_today_characters(), read);
    const int position = body_position();
    const auto bookmark = niratan::books::BookStorage(niratan::storage::data_root())
                              .load_bookmark(folder.toStdString());
    QVERIFY(bookmark.has_value());
    QCOMPARE(bookmark->character_count, read);

    window->close();
    reader_->closeBook();
    QVERIFY(reader_->openBook(folder));
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window));
    QTRY_VERIFY(!reader_->restoring());
    if (continuous) {
        const QVariant top = run_reader_javascript(
            web,
            QStringLiteral("const p = document.querySelectorAll('.prose')[%1];"
                           "const range = document.createRange();"
                           "range.setStart(p.firstChild, 0); range.setEnd(p.firstChild, 1);"
                           "Math.round(range.getBoundingClientRect().top)")
                .arg(read / paragraph_length));
        QVERIFY(top.isValid());
        QVERIFY(qAbs(top.toInt()) <= 1);
    } else {
        QCOMPARE(body_position(), position);
    }
    QCOMPARE(reader_->statistics_today_characters(), read);
    window->close();
}

void ReaderPresentationTest::backward_wheel_restores_last_page_data() {
    QTest::addColumn<bool>("touchpad");
    QTest::addColumn<bool>("illustration");
    QTest::newRow("illustration-mouse") << false << true;
    QTest::newRow("illustration-touchpad") << true << true;
    QTest::newRow("prose-mouse") << false << false;
    QTest::newRow("prose-touchpad") << true << false;
}

void ReaderPresentationTest::backward_wheel_restores_last_page() {
    QFETCH(bool, touchpad);
    QFETCH(bool, illustration);
    QVERIFY(write_global_settings(true, true));
    auto settings = base_settings();
    settings.vertical_writing = true;
    settings.horizontal_padding = 10;
    settings.vertical_padding = 15;
    QVERIFY(apply_settings(settings));

    // Some illustration pages have a trailing empty column from the
    // publisher's layout. Keep that column free of any rendered text or art.
    const auto art = QByteArrayLiteral("<svg xmlns='http://www.w3.org/2000/svg' width='1127' "
                                       "height='1600'><rect width='1127' height='1600'/></svg>")
                         .toBase64();
    auto first = "</p><img id='illustration' src='data:image/svg+xml;base64," + art.toStdString() +
        "'/><div style='break-before:column; inline-size:10px; block-size:10px'></div><p>";
    if (!illustration) {
        first = "</p>";
        const auto prose = QString(45, QChar(u'あ')).toStdString();
        for (int paragraph = 0; paragraph < 24; ++paragraph) {
            first += "<p>" + prose + "</p>";
        }
        first += "<p>";
    }
    const auto source = niratan::storage::data_root() / "last-page.epub";
    QVERIFY(niratan::test::write_epub(source, std::string("Last page ") + QTest::currentDataTag(),
                                      first, "本文"));

    auto* profile = QWebEngineProfile::defaultProfile();
    niratan::ui::ReaderSchemeHandler handler;
    handler.set_view_model(reader_);
    profile->installUrlSchemeHandler(QByteArrayLiteral("reader"), &handler);
    const auto remove_handler = qScopeGuard([&] { profile->removeUrlSchemeHandler(&handler); });
    object_.reset();
    window_.reset();
    page_ = nullptr;

    QQmlApplicationEngine engine;
    engine.loadFromModule(QStringLiteral("Niratan"), QStringLiteral("ReaderWindow"));
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));
    QVERIFY(window != nullptr);
    QVERIFY(niratan::test::import_and_open(
        *reader_, QUrl::fromLocalFile(QString::fromStdString(source.string()))));
    window->resize(1100, 760);
    window->show();
    window->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(window));
    auto* web = item_named(window->contentItem(), QStringLiteral("readerWeb"));
    QVERIFY(web != nullptr);
    QQmlEngine::setObjectOwnership(&js_receiver_, QQmlEngine::CppOwnership);
    engine.globalObject().setProperty(QStringLiteral("hoshiTestReceiver"),
                                      engine.newQObject(&js_receiver_));
    const auto illustration_visible = [&] {
        return run_reader_javascript(web, QStringLiteral(R"JS(
            (() => {
                const img = document.getElementById('illustration');
                if (!img?.naturalWidth) return false;
                const rect = img.getBoundingClientRect();
                return rect.bottom > 0 && rect.top < innerHeight &&
                    rect.right > 0 && rect.left < innerWidth;
            })()
        )JS"))
            .toBool();
    };
    const QString root_opacity =
        QStringLiteral("getComputedStyle(document.documentElement).opacity");
    QTRY_VERIFY(!reader_->restoring());
    QCOMPARE(run_reader_javascript(web, root_opacity).toString(), QStringLiteral("1"));
    QVERIFY(run_reader_javascript(web,
                                  QStringLiteral("const c = window.hoshiReader.getScrollContext();"
                                                 "c.maxScroll >= c.pageSize"))
                .toBool());

    static const QPointingDevice trackpad(
        QStringLiteral("test touchpad"), 9004, QInputDevice::DeviceType::TouchPad,
        QPointingDevice::PointerType::Finger, QInputDevice::Capability::Position, 1, 0);
    const auto* device = touchpad ? &trackpad : QPointingDevice::primaryPointingDevice();
    const QPointF point(250, 300);
    ulong timestamp = 100000;
    const auto wheel = [&](int delta) {
        QWheelEvent event(point, window->mapToGlobal(point), touchpad ? QPoint(0, delta) : QPoint(),
                          QPoint(0, delta), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false,
                          Qt::MouseEventNotSynthesized, device);
        event.setTimestamp(timestamp += 250);
        QCoreApplication::sendEvent(window, &event);
    };
    int last_offset = 0;
    if (illustration) {
        QVERIFY(illustration_visible());
        reader_->goToChapter(1);
    } else {
        reader_->toggleTracking();
        QVERIFY(reader_->tracking());
        QTest::qWait(20);
        for (int page = 0; page < 10 && reader_->chapter_index() == 0; ++page) {
            last_offset = reader_->character_offset();
            wheel(-120);
            QTRY_VERIFY(reader_->chapter_index() == 1 || reader_->character_offset() > last_offset);
            // The page ignores a wheel within 170 ms of its last page turn.
            QTRY_VERIFY(run_reader_javascript(
                            web,
                            QStringLiteral("Date.now() - (window.hoshiLastWheelNavigationTime"
                                           " || 0) >= 170"))
                            .toBool());
        }
        QVERIFY(last_offset > 0);
    }
    QTRY_COMPARE(reader_->chapter_index(), 1);
    QTRY_VERIFY(!reader_->restoring());
    QCOMPARE(run_reader_javascript(web, root_opacity).toString(), QStringLiteral("1"));
    wheel(120);
    QTRY_COMPARE(reader_->chapter_index(), 0);
    QTRY_VERIFY(!reader_->restoring());
    QCOMPARE(run_reader_javascript(web, root_opacity).toString(), QStringLiteral("1"));
    if (illustration) {
        QVERIFY(illustration_visible());
    } else {
        QCOMPARE(reader_->statistics_today_characters(), last_offset);
        const auto bookmark = niratan::books::BookStorage(niratan::storage::data_root())
                                  .load_bookmark(reader_->book_folder().toStdString());
        QVERIFY(bookmark.has_value());
        QCOMPARE(bookmark->chapter_index, 0);
        QCOMPARE(bookmark->character_count, last_offset);
    }
    QCOMPARE(reader_->character_offset(), last_offset);
}

QQuickWindow* ReaderPresentationTest::open_reader_window(QQmlApplicationEngine& engine,
                                                         const std::filesystem::path& source) {
    object_.reset();
    window_.reset();
    page_ = nullptr;
    engine.loadFromModule(QStringLiteral("Niratan"), QStringLiteral("ReaderWindow"));
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));
    if (window == nullptr ||
        (!source.empty() &&
         !niratan::test::import_and_open(
             *reader_, QUrl::fromLocalFile(QString::fromStdString(source.string()))))) {
        return nullptr;
    }
    window->resize(1100, 760);
    window->show();
    window->requestActivate();
    if (!QTest::qWaitForWindowActive(window)) {
        return nullptr;
    }
    QQmlEngine::setObjectOwnership(&js_receiver_, QQmlEngine::CppOwnership);
    engine.globalObject().setProperty(QStringLiteral("hoshiTestReceiver"),
                                      engine.newQObject(&js_receiver_));
    return window;
}

// The chapter is the one chapterUrl names: the web view's own history, here a
// mouse back button, must not load an earlier chapter under the current token.
void ReaderPresentationTest::the_back_button_keeps_the_chapter() {
    const auto source = niratan::storage::data_root() / "history-buttons.epub";
    QVERIFY(niratan::test::write_epub(source, "History buttons", "一章", "二章"));
    auto* profile = QWebEngineProfile::defaultProfile();
    niratan::ui::ReaderSchemeHandler handler;
    handler.set_view_model(reader_);
    profile->installUrlSchemeHandler(QByteArrayLiteral("reader"), &handler);
    const auto remove_handler = qScopeGuard([&] { profile->removeUrlSchemeHandler(&handler); });

    QQmlApplicationEngine engine;
    QQuickWindow* window = open_reader_window(engine, source);
    QVERIFY(window != nullptr);
    auto* web = item_named(window->contentItem(), QStringLiteral("readerWeb"));
    QVERIFY(web != nullptr);
    QTRY_VERIFY(!reader_->restoring());
    reader_->goToChapter(1);
    QTRY_VERIFY(!reader_->restoring());

    const QPointF point(250, 300);
    QMouseEvent press(QEvent::MouseButtonPress, point, window->mapToGlobal(point), Qt::BackButton,
                      Qt::BackButton, Qt::NoModifier);
    QCoreApplication::sendEvent(window, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, point, window->mapToGlobal(point),
                        Qt::BackButton, Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(window, &release);
    QVERIFY(run_reader_javascript(web,
                                  QStringLiteral("window.hoshiTestFrames = 0;"
                                                 " requestAnimationFrame(() =>"
                                                 " requestAnimationFrame(() =>"
                                                 " { window.hoshiTestFrames = 2; })); 1"))
                .isValid());
    QTRY_VERIFY(
        run_reader_javascript(web, QStringLiteral("window.hoshiTestFrames === 2")).toBool());
    QTRY_VERIFY(!web->property("loading").toBool());

    QCOMPARE(run_reader_javascript(web, QStringLiteral("location.pathname")).toString(),
             QStringLiteral("/second.xhtml"));
    QCOMPARE(reader_->chapter_index(), 1);
}

// Link wiring through the navigation policy: anchors in the rendered document
// are clicked, so interception, lookup dismissal and the browser-side jump all
// run. A same-spine destination below the first viewport stores the DOM
// progress it reached; a missing fragment restores zero; a present-empty
// fragment is observed at the reader's jumpToFragment call. Cross-spine
// present-empty and missing fragments keep their initial restore expressions.
void ReaderPresentationTest::history_link_wiring() {
    const QString source = data_root_.path() + QStringLiteral("/links.epub");
    QVERIFY(write_link_book(source.toStdString()));

    object_.reset();
    window_.reset();
    page_ = nullptr;
    engine_.globalObject().setProperty(QStringLiteral("hoshiTestReceiver"),
                                       engine_.newQObject(&js_receiver_));
    auto* handler = new niratan::ui::ReaderSchemeHandler(QWebEngineProfile::defaultProfile());
    handler->set_view_model(reader_);
    QWebEngineProfile::defaultProfile()->installUrlSchemeHandler(QByteArrayLiteral("reader"),
                                                                 handler);
    QVERIFY(niratan::test::import_and_open(*reader_, QUrl::fromLocalFile(source)));
    const QString folder = reader_->book_folder();
    QVERIFY(create_page(1100, 760));
    const QString chapter_url = reader_->chapter_url();
    QVERIFY(!chapter_url.isEmpty());

    QQuickItem* web = find("readerWeb");
    QVERIFY(web != nullptr);

    // Runs a script in the chapter and returns the callback's value.
    const auto run_js = [this, web](const QString& script) {
        return run_reader_javascript(web, script);
    };

    // create_page can complete the model restore before Chromium loads the chapter.
    QTRY_VERIFY_WITH_TIMEOUT(
        run_js(QStringLiteral(
                   "window.hoshiReaderRestoreToken === '%1' && "
                   "['link-target', 'link-plain', 'link-empty'].every(id => "
                   "document.getElementById(id) instanceof HTMLAnchorElement) && "
                   "['calculateProgress', 'jumpToFragment', 'restoreProgress'].every(method => "
                   "typeof window.hoshiReader?.[method] === 'function')")
                   .arg(revision(*reader_)))
            .toBool(),
        10000);

    // A user click on an anchor, which the navigation policy sees as a link.
    const auto click_anchor = [this, web, &run_js](const QString& id) {
        const QVariant rect =
            run_js(QStringLiteral("(function() { var r = document.getElementById(\"%1\")"
                                  ".getBoundingClientRect();"
                                  " return [r.left + r.width / 2, r.top + r.height / 2]; })()")
                       .arg(id));
        const QVariantList point = rect.toList();
        QVERIFY2(point.size() == 2, qPrintable(id));
        const QPointF scene =
            web->mapToScene(QPointF(point.at(0).toDouble(), point.at(1).toDouble()));
        QTest::mouseClick(window_.get(), Qt::LeftButton, Qt::NoModifier, scene.toPoint());
    };

    // The anchors sit at the chapter start; a jump leaves them off-screen.
    const auto scroll_to_start = [&run_js] {
        const QVariant value = run_js(QStringLiteral(
            "window.hoshiReader.setScrollOffset(window.hoshiReader.getScrollContext(), 0); 1"));
        QVERIFY(value.isValid());
        QTRY_VERIFY(
            run_js(QStringLiteral("(function() { var r = document.getElementById(\"link-plain\")"
                                  ".getBoundingClientRect();"
                                  " var x = r.left + r.width / 2, y = r.top + r.height / 2;"
                                  " return x >= 0 && x <= innerWidth && y >= 0 && y <= innerHeight;"
                                  " })()"))
                .toBool());
    };

    QQuickItem* surface = find("readerLookupSurface");
    QVERIFY(surface != nullptr);
    open_lookup();
    QVERIFY(surface->isVisible());

    click_anchor(QStringLiteral("link-target"));
    QTRY_VERIFY(!surface->isVisible());
    QCOMPARE(reader_->chapter_url(), chapter_url);
    QTRY_VERIFY_WITH_TIMEOUT(reader_->chapter_progress() > 0.0, 10000);
    QVERIFY(!reader_->property("internalJumpInProgress").toBool());
    // The stored position is the DOM's own progress after the jump, not the
    // origin the model recorded before it.
    const QVariant dom_result = run_js(QStringLiteral("window.hoshiReader.calculateProgress()"));
    QCOMPARE(dom_result.typeId(), QMetaType::Double);
    const double dom_progress = dom_result.toDouble();
    QVERIFY(dom_progress > 0.0);
    QCOMPARE(reader_->chapter_progress(), dom_progress);
    auto bookmark = niratan::books::BookStorage(niratan::storage::data_root())
                        .load_bookmark(folder.toStdString());
    QVERIFY(bookmark.has_value());
    QVERIFY(bookmark->progress > 0.0);
    QCOMPARE(bookmark->progress, dom_progress);

    scroll_to_start();
    QVERIFY(reader_->chapter_progress() > 0.0);
    click_anchor(QStringLiteral("link-plain"));
    QCOMPARE(reader_->chapter_url(), chapter_url);
    QTRY_COMPARE_WITH_TIMEOUT(reader_->chapter_progress(), 0.0, 10000);
    bookmark = niratan::books::BookStorage(niratan::storage::data_root())
                   .load_bookmark(folder.toStdString());
    QVERIFY(bookmark.has_value());
    QCOMPARE(bookmark->progress, 0.0);

    // Observe the jumpToFragment and restoreProgress calls the empty-fragment
    // click actually makes.
    QVERIFY(run_js(QStringLiteral("window.hoshiObserved = { jump: [], restore: 0 };"
                                  "var reader = window.hoshiReader;"
                                  "var jump = reader.jumpToFragment.bind(reader);"
                                  "reader.jumpToFragment = function(...args) {"
                                  "  window.hoshiObserved.jump.push(args);"
                                  "  return jump.apply(this, args); };"
                                  "var restore = reader.restoreProgress.bind(reader);"
                                  "reader.restoreProgress = function(...args) {"
                                  "  window.hoshiObserved.restore += 1;"
                                  "  return restore.apply(this, args); }; 1"))
                .isValid());
    click_anchor(QStringLiteral("link-empty"));
    QCOMPARE(reader_->chapter_url(), chapter_url);
    QJsonObject observed;
    for (int attempt = 0; attempt < 100; ++attempt) {
        observed =
            QJsonDocument::fromJson(
                run_js(QStringLiteral("JSON.stringify(window.hoshiObserved)")).toString().toUtf8())
                .object();
        if (!observed.value(QStringLiteral("jump")).toArray().isEmpty() ||
            observed.value(QStringLiteral("restore")).toInt() > 0) {
            break;
        }
        QTest::qWait(20);
    }
    const QJsonArray jumps = observed.value(QStringLiteral("jump")).toArray();
    QCOMPARE(jumps.size(), 1);
    QCOMPARE(jumps.at(0).toArray(), QJsonArray{QStringLiteral("")});
    QCOMPARE(observed.value(QStringLiteral("restore")).toInt(), 0);
    QTRY_COMPARE_WITH_TIMEOUT(reader_->chapter_progress(), 0.0, 10000);

    QVERIFY(reader_->jumpToLink(QUrl(QStringLiteral("reader://book/second.xhtml#"))));
    QCOMPARE(reader_->chapter_index(), 1);
    QCOMPARE(reader_->chapter_progress(), 0.0);
    const QString empty_fragment_document =
        QString::fromStdString(reader_->document_for("second.xhtml"));
    QVERIFY(empty_fragment_document.contains(
        QStringLiteral("return window.hoshiReader.jumpToFragment(\"\")")));
    QVERIFY(!empty_fragment_document.contains(
        QStringLiteral("return window.hoshiReader.restoreProgress(")));

    QTRY_VERIFY_WITH_TIMEOUT(!reader_->restoring(), 10000);
    reader_->navigateBackwards();
    QTRY_VERIFY_WITH_TIMEOUT(!reader_->restoring(), 10000);
    QVERIFY(reader_->jumpToLink(QUrl(QStringLiteral("reader://book/second.xhtml"))));
    QCOMPARE(reader_->chapter_index(), 1);
    QCOMPARE(reader_->chapter_progress(), 0.0);
    const QString absent_fragment_document =
        QString::fromStdString(reader_->document_for("second.xhtml"));
    QVERIFY(absent_fragment_document.contains(
        QStringLiteral("return window.hoshiReader.restoreProgress(0)")));
    QVERIFY(!absent_fragment_document.contains(
        QStringLiteral("return window.hoshiReader.jumpToFragment(")));
}

// run_reader_javascript for a popup view of this test's engine.
QVariant ReaderPresentationTest::popup_js(QQuickItem* web, const QString& script) {
    QQmlEngine* engine = qmlEngine(web);
    QQmlEngine::setObjectOwnership(&js_receiver_, QQmlEngine::CppOwnership);
    engine->globalObject().setProperty(QStringLiteral("hoshiTestReceiver"),
                                       engine->newQObject(&js_receiver_));
    return run_reader_javascript(web, script);
}

// The visible lookup cards. There is at most one per root lookup: a selection
// inside it is looked up in place.
QList<QQuickItem*> ReaderPresentationTest::popup_stack() const {
    QList<QQuickItem*> stack;
    for (QQuickItem* surface : items_named(page_, QStringLiteral("readerLookupSurface"))) {
        if (shown(surface)) {
            stack.append(surface);
        }
    }
    return stack;
}

QQuickItem* ReaderPresentationTest::popup_web(QQuickItem* surface) const {
    return niratan::test::web_view_in(surface);
}

// The scene rectangle of the first character of `text` inside `selector` of the
// popup's own document; false while the document has not rendered it.
bool ReaderPresentationTest::popup_word_rect(QQuickItem* surface, const QString& selector,
                                             const QString& text, QRectF* rect) {
    QQuickItem* web = popup_web(surface);
    if (web == nullptr) {
        return false;
    }
    const QString script =
        QStringLiteral(R"JS((function() {
            if (typeof window.webkit?.messageHandlers?.textSelected !== 'object') return '';
            const walker = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT);
            let node;
            while ((node = walker.nextNode())) {
                const at = node.textContent.indexOf(%1);
                if (at < 0 || !node.parentElement.closest(%2)) continue;
                const range = document.createRange();
                range.setStart(node, at);
                range.setEnd(node, at + 1);
                const box = range.getBoundingClientRect();
                return JSON.stringify([box.x, box.y, box.width, box.height]);
            }
            return '';
        })())JS")
            .arg(QString::fromUtf8(QJsonDocument(QJsonArray{text}).toJson(QJsonDocument::Compact))
                     .mid(1)
                     .chopped(1),
                 QString::fromUtf8(
                     QJsonDocument(QJsonArray{selector}).toJson(QJsonDocument::Compact))
                     .mid(1)
                     .chopped(1));
    const QJsonArray box =
        QJsonDocument::fromJson(popup_js(web, script).toString().toUtf8()).array();
    if (box.size() != 4) {
        return false;
    }
    const QPointF origin = web->mapToScene(QPointF(box.at(0).toDouble(), box.at(1).toDouble()));
    *rect = QRectF(origin, QSizeF(box.at(2).toDouble(), box.at(3).toDouble()));
    return true;
}

// A real click on the first character of `text` in a glossary of the popup.
bool ReaderPresentationTest::click_popup_word(QQuickItem* surface, const QString& text,
                                              QRectF* rect) {
    QRectF found;
    const bool ready = QTest::qWaitFor(
        [&] { return popup_word_rect(surface, QStringLiteral(".glossary-content"), text, &found); },
        10000);
    if (!ready) {
        return false;
    }
    if (rect != nullptr) {
        *rect = found;
    }
    click_at(found.center());
    return true;
}

namespace {

QRectF scene_rect_of(QQuickItem* item) {
    return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
}

}  // namespace

// The expression of the first entry the card's document shows now.
QString ReaderPresentationTest::shown_expression(QQuickItem* surface) {
    QQuickItem* web = popup_web(surface);
    return web == nullptr
        ? QString()
        : popup_js(web, QStringLiteral("String(window.lookupEntries?.[0]?.expression ?? '')"))
              .toString();
}

// The card keeps the root lookup's Sasayaki controls at every step, under the
// root's rule (a cue and audio). They act on the root cue: Replay plays it. A
// note mined at a nested step still carries no cue: the step's mining model
// asks for no cue clip and the {sasayaki-audio} field stays empty. The card
// records only the root's pause, and closing it from a nested step resumes
// that pause.
void ReaderPresentationTest::a_nested_step_keeps_the_root_cue_controls() {
    auto settings = base_settings();
    settings.popup_action_bar = true;
    QVERIFY(apply_settings(settings));
    SasayakiViewModel* player = nullptr;
    load_matched_audio(player);
    QVERIFY(player != nullptr);
    player->togglePlayback();
    QTRY_VERIFY_WITH_TIMEOUT(player->playing(), 10000);

    open_lookup();
    QTRY_COMPARE(popup_stack().size(), qsizetype(1));
    QQuickItem* card = popup_stack().first();
    QTRY_VERIFY_WITH_TIMEOUT(!player->playing(), 10000);
    QQuickItem* controls = item_named(card, QStringLiteral("lookupSasayakiControls"));
    QVERIFY(shown(controls));
    QVERIFY(card->property("hasPopupCue").toBool());
    // The card settles from its entrance before its frame is read.
    QTRY_VERIFY(!card->property("animating").toBool());
    const QRectF controls_rect = scene_rect_of(controls);

    QVERIFY(click_popup_word(card, QStringLiteral("生徒")));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), QStringLiteral("生徒"), 10000);
    QVERIFY(shown(controls));
    QVERIFY(card->property("hasPopupCue").toBool());
    QCOMPARE(scene_rect_of(controls), controls_rect);
    QVERIFY(!player->playing());

    QSignalSpy playing_changed(player, &SasayakiViewModel::playingChanged);
    click(item_named(card, QStringLiteral("lookupBackButton")));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), kWord, 10000);
    QVERIFY(shown(controls));
    click(item_named(card, QStringLiteral("lookupForwardButton")));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), QStringLiteral("生徒"), 10000);
    QVERIFY(shown(controls));
    QVERIFY2(playing_changed.isEmpty() && !player->playing(),
             "moving through the steps resumed Sasayaki");

    click(item_named(card, QStringLiteral("lookupCloseButton")));
    QTRY_COMPARE(popup_stack().size(), qsizetype(0));
    QTRY_VERIFY_WITH_TIMEOUT(player->playing(), 10000);

    // Replay at a nested step plays the root lookup's cue.
    open_lookup();
    QTRY_COMPARE(popup_stack().size(), qsizetype(1));
    card = popup_stack().first();
    QTRY_VERIFY_WITH_TIMEOUT(!player->playing(), 10000);
    const QVariant cue = card->property("popupCue");
    const QString root_cue = cue.metaType() == QMetaType::fromType<QJSValue>()
        ? cue.value<QJSValue>().property(QStringLiteral("id")).toString()
        : cue.toMap().value(QStringLiteral("id")).toString();
    QVERIFY(!root_cue.isEmpty());
    QVERIFY(click_popup_word(card, QStringLiteral("生徒")));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), QStringLiteral("生徒"), 10000);
    click(item_named(card, QStringLiteral("lookupSasayakiReplay")));
    QTRY_VERIFY_WITH_TIMEOUT(player->playing(), 10000);
    QCOMPARE(player->property("currentCueId").toString(), root_cue);
    player->togglePlayback();
    QTRY_VERIFY(!player->playing());

    // A mine at the nested step carries no cue.
    AnkiStub anki;
    anki.responses["version"] = {{"result", 6}};
    anki.responses["deckNames"] = {{"result", QJsonArray{"Mining"}}};
    anki.responses["modelNames"] = {{"result", QJsonArray{"Lapis"}}};
    anki.responses["findNotes"] = {{"result", QJsonArray{}}};
    anki.model_field_responses["Lapis"] = {
        {"result", QJsonArray{"Expression", "Sentence", "SentenceAudio"}}};
    {
        const auto data_root = niratan::storage::data_root();
        niratan::profiles::ProfileRepository profiles{data_root};
        niratan::anki::AnkiConfigStore store{data_root, profiles};
        store.settings().transport->url = anki.url();
        store.settings().selected_deck = "Mining";
        store.settings().selected_note_type = "Lapis";
        store.settings().field_mappings = {{"Expression", "{expression}"},
                                           {"Sentence", "{sentence}"},
                                           {"SentenceAudio", "{sasayaki-audio}"}};
        QVERIFY(store.save().ok);
    }
    QObject* step_mining = card->property("activeMining").value<QObject*>();
    QVERIFY(step_mining != nullptr);
    QVERIFY(step_mining != card->property("miningModel").value<QObject*>());
    QSignalSpy cue_audio(step_mining, SIGNAL(sasayakiAudioRequested(QString, QString, int, int)));
    QQuickItem* web = popup_web(card);
    QJsonArray box;
    QVERIFY(QTest::qWaitFor(
        [&] {
            box = QJsonDocument::fromJson(popup_js(web, QStringLiteral(R"JS((function() {
                          const slot = document.querySelector(
                              '.button-slot[data-kind="mine"][data-entry-index="0"]');
                          if (!slot || slot.dataset.enabled !== 'true') return '';
                          const box = slot.getBoundingClientRect();
                          return JSON.stringify([box.x, box.y, box.width, box.height]);
                      })())JS"))
                                              .toString()
                                              .toUtf8())
                      .array();
            return box.size() == 4;
        },
        10000));
    click_at(web->mapToScene(QPointF(box.at(0).toDouble() + box.at(2).toDouble() / 2,
                                     box.at(1).toDouble() + box.at(3).toDouble() / 2)));
    QTRY_VERIFY_WITH_TIMEOUT(anki.actions().contains(QStringLiteral("addNote")), 10000);
    const QJsonObject fields = anki.params(QStringLiteral("addNote"))
                                   .value(QStringLiteral("note"))
                                   .toObject()
                                   .value(QStringLiteral("fields"))
                                   .toObject();
    QCOMPARE(fields.value(QStringLiteral("Expression")).toString(), QStringLiteral("生徒"));
    QVERIFY(!fields.value(QStringLiteral("Sentence")).toString().isEmpty());
    QCOMPARE(fields.value(QStringLiteral("SentenceAudio")).toString(), QString());
    QCOMPARE(cue_audio.size(), 0);
    click(item_named(card, QStringLiteral("lookupCloseButton")));
    QTRY_COMPARE(popup_stack().size(), qsizetype(0));
}

namespace {

// Several pages of vertical text around `lead`.
QString long_chapter(const QString& lead) {
    QString chapter = lead + QStringLiteral("</p>");
    for (int paragraph = 0; paragraph < 30; ++paragraph) {
        chapter += QStringLiteral("<p>") + QString(120, QChar(u'あ')) + QStringLiteral("</p>");
    }
    return chapter + QStringLiteral("<p id='target'>到達点");
}

}  // namespace

void ReaderPresentationTest::open_book_window(const QString& first, const QString& second,
                                              bool vertical, int pictures) {
    auto settings = *saved_;
    settings.vertical_writing = vertical;
    settings.horizontal_padding = 10;
    settings.vertical_padding = 15;
    QVERIFY(apply_settings(settings));
    const auto source = niratan::storage::data_root() / "window.epub";
    QVERIFY(niratan::test::write_epub(source,
                                      std::string("窓の本 ") + QTest::currentTestFunction() +
                                          (QTest::currentDataTag() ? QTest::currentDataTag() : ""),
                                      first.toStdString(), second.toStdString()));
    if (pictures > 0) {
        int error = 0;
        zip_t* archive = zip_open(source.c_str(), 0, &error);
        QVERIFY(archive != nullptr);
        for (int i = 0; i < pictures; ++i) {
            zip_file_add(archive, (std::to_string(i) + ".png").c_str(),
                         zip_source_buffer(archive, kPixel.constData(),
                                           static_cast<zip_uint64_t>(kPixel.size()), 0),
                         0);
        }
        QCOMPARE(zip_close(archive), 0);
    }
    book_handler_ = std::make_unique<niratan::ui::ReaderSchemeHandler>();
    book_handler_->set_view_model(reader_);
    QWebEngineProfile::defaultProfile()->installUrlSchemeHandler(QByteArrayLiteral("reader"),
                                                                 book_handler_.get());
    book_engine_ = std::make_unique<QQmlApplicationEngine>();
    book_window_ = open_reader_window(*book_engine_, source);
    QVERIFY(book_window_ != nullptr);
    book_web_ = item_named(book_window_->contentItem(), QStringLiteral("readerWeb"));
    QVERIFY(book_web_ != nullptr);
    page_ = book_web_->parentItem();
    QTRY_VERIFY_WITH_TIMEOUT(!reader_->restoring(), 10000);
}

void ReaderPresentationTest::click_in_window(QPointF point, Qt::MouseButton button) {
    QTest::mouseClick(book_window_, button, Qt::NoModifier, point.toPoint());
}

void ReaderPresentationTest::click_in_window(QQuickItem* item) {
    QVERIFY(niratan::test::wait_until_clickable(item));
    click_in_window(item->mapToScene(QPointF(item->width() / 2, item->height() / 2)));
}

QPointF ReaderPresentationTest::chapter_point(const QString& expression) {
    const QVariantList point =
        run_reader_javascript(book_web_,
                              QStringLiteral("(() => { const r = (%1).getClientRects()[0];"
                                             " return [r.left + r.width / 2, r.top + r.height / 2];"
                                             " })()")
                                  .arg(expression))
            .toList();
    return point.size() == 2
        ? book_web_->mapToScene(QPointF(point.at(0).toDouble(), point.at(1).toDouble()))
        : QPointF();
}

void ReaderPresentationTest::press(Qt::Key key, const QString& text) {
    QTest::sendKeyEvent(QTest::Click, book_window_, key, text, Qt::NoModifier);
}

int ReaderPresentationTest::chapter_scroll() {
    return run_reader_javascript(
               book_web_,
               QStringLiteral("Math.round(Math.abs(scrollX) + scrollY + document.body.scrollTop"
                              " + Math.abs(document.body.scrollLeft))"))
        .toInt();
}

void ReaderPresentationTest::space_turns_the_page() {
    QTRY_VERIFY_WITH_TIMEOUT(!reader_->restoring(), 10000);
    const int before = chapter_scroll();
    press(Qt::Key_Space, QStringLiteral(" "));
    QTRY_VERIFY2(chapter_scroll() > before,
                 qPrintable(QStringLiteral("the keyboard is on %1")
                                .arg(QDebug::toString(book_window_->activeFocusItem()))));
}

void ReaderPresentationTest::give_the_chapter_the_keyboard() {
    click_in_window(QPointF(20, 380));
    QTRY_VERIFY(page_->property("focusMode").toBool());
    QVERIFY(book_web_->hasActiveFocus());
    press(Qt::Key_F, QStringLiteral("f"));
    QTRY_VERIFY(!page_->property("focusMode").toBool());
}

// Stands in for the desktop's browser.
class BrowserStub : public QObject {
    Q_OBJECT

   public:
    BrowserStub() { QDesktopServices::setUrlHandler(QStringLiteral("https"), this, "open"); }
    ~BrowserStub() override { QDesktopServices::unsetUrlHandler(QStringLiteral("https")); }
    QList<QUrl> opened;

    Q_INVOKABLE void open(const QUrl& url) { opened.append(url); }
};

void ReaderPresentationTest::links_open_their_target_and_keep_the_book_data() {
    QTest::addColumn<QString>("href");
    QTest::addColumn<int>("chapter");
    QTest::addColumn<QUrl>("browser");
    QTest::newRow("another chapter") << "second.xhtml" << 1 << QUrl();
    QTest::newRow("the same chapter") << "first.xhtml#target" << 0 << QUrl();
    QTest::newRow("a web address")
        << "https://example.invalid/a" << 0 << QUrl(QStringLiteral("https://example.invalid/a"));
    QTest::newRow("a missing file") << "gone.xhtml" << 0 << QUrl();
    QTest::newRow("another chapter in a new window")
        << "second.xhtml' target='_blank" << 1 << QUrl();
    QTest::newRow("a web address in a new window")
        << "https://example.invalid/a' target='_blank" << 0
        << QUrl(QStringLiteral("https://example.invalid/a"));
}

// Every link leaves the chapter's document to the reader: a link never loads
// in the view, and the page still answers to the keyboard afterwards.
void ReaderPresentationTest::links_open_their_target_and_keep_the_book() {
    QFETCH(QString, href);
    QFETCH(int, chapter);
    QFETCH(QUrl, browser);
    BrowserStub desktop;
    const QString text =
        long_chapter(QStringLiteral("<a id='link' href='%1'>リンク</a>").arg(href));
    open_book_window(text, text);
    if (QTest::currentTestFailed()) {
        return;
    }
    click_in_window(chapter_point(QStringLiteral("document.getElementById('link')")));
    if (chapter != 0) {
        QTRY_COMPARE_WITH_TIMEOUT(reader_->chapter_index(), chapter, 5000);
    } else if (href.contains(QLatin1Char('#'))) {
        QTRY_VERIFY_WITH_TIMEOUT(reader_->chapter_progress() > 0.5, 5000);
        return;
    } else if (!browser.isEmpty()) {
        QTRY_COMPARE_WITH_TIMEOUT(desktop.opened, QList<QUrl>{browser}, 5000);
    } else {
        QTest::qWait(500);
        QVERIFY(desktop.opened.isEmpty());
    }
    QTRY_VERIFY_WITH_TIMEOUT(!reader_->restoring(), 10000);
    QCOMPARE(run_reader_javascript(book_web_, QStringLiteral("location.pathname")).toString(),
             QUrl(reader_->chapter_url()).path());
    QCOMPARE(reader_->chapter_index(), chapter);
    space_turns_the_page();
}

void ReaderPresentationTest::a_note_link_jumps_within_the_open_chapter_data() {
    QTest::addColumn<QString>("href");
    QTest::addColumn<bool>("continuous");
    QTest::newRow("paged") << "#target" << false;
    QTest::newRow("paged, with the file's name") << "first.xhtml#target" << false;
    QTest::newRow("continuous") << "#target" << true;
}

// Both spellings of a link into the open chapter, a footnote's as a rule, show
// its target in the document that is open, save that place and offer the way
// back, as often as the link is used.
void ReaderPresentationTest::a_note_link_jumps_within_the_open_chapter() {
    QFETCH(QString, href);
    QFETCH(bool, continuous);
    auto settings = *saved_;
    settings.continuous_mode = continuous;
    QVERIFY(apply_settings(settings));
    open_book_window(long_chapter(QStringLiteral("<a id='link' href='%1'>注</a>").arg(href)),
                     QStringLiteral("次"));
    if (QTest::currentTestFailed()) {
        return;
    }
    const QString target_shown = QStringLiteral(
        "(() => { const r = document.getElementById('target').getBoundingClientRect();"
        " return r.right > 0 && r.left < innerWidth && r.bottom > 0 && r.top < innerHeight; })()");
    for (int use = 0; use < 2; ++use) {
        QCOMPARE(reader_->back_target(), -1);
        const QString document = reader_->chapter_url();
        QVERIFY(run_reader_javascript(book_web_, QStringLiteral("window.stillOpen = 1")).isValid());
        QVERIFY(!run_reader_javascript(book_web_, target_shown).toBool());
        click_in_window(chapter_point(QStringLiteral("document.getElementById('link')")));
        QTRY_VERIFY_WITH_TIMEOUT(reader_->chapter_progress() > 0.5, 5000);
        QVERIFY(run_reader_javascript(book_web_, target_shown).toBool());
        QCOMPARE(run_reader_javascript(book_web_, QStringLiteral("window.stillOpen")).toInt(), 1);
        QCOMPARE(reader_->chapter_url(), document);
        const auto bookmark = niratan::books::BookStorage(niratan::storage::data_root())
                                  .load_bookmark(reader_->book_folder().toStdString());
        QVERIFY(bookmark.has_value());
        QCOMPARE(bookmark->progress, reader_->chapter_progress());

        QCOMPARE(reader_->back_target(), 0);
        click_in_window(find("readerBackButton"));
        QTRY_COMPARE(reader_->chapter_progress(), 0.0);
        QTRY_VERIFY_WITH_TIMEOUT(!reader_->restoring(), 10000);
        QTRY_COMPARE(chapter_scroll(), 0);
    }
    space_turns_the_page();
}

void ReaderPresentationTest::a_closed_tool_gives_the_keyboard_back_data() {
    QTest::addColumn<QString>("tool");
    QTest::newRow("a search result") << "search";
    QTest::newRow("jump to") << "jump";
    QTest::newRow("the gallery") << "gallery";
    QTest::newRow("a panel's close button") << "close";
}

void ReaderPresentationTest::a_closed_tool_gives_the_keyboard_back() {
    QFETCH(QString, tool);
    open_book_window(long_chapter(QStringLiteral("さがすことば")),
                     long_chapter(QStringLiteral("終章")));
    if (QTest::currentTestFailed()) {
        return;
    }
    give_the_chapter_the_keyboard();
    if (tool == QLatin1String("gallery")) {
        click_in_window(find("readerGalleryButton"));
        QTRY_COMPARE(page_->property("activeTool").toString(), QStringLiteral("gallery"));
        press(Qt::Key_Escape, QStringLiteral("\x1b"));
    } else {
        click_in_window(find("readerGoToButton"));
        QTRY_VERIFY(open_panel("readerLeadingPanel") != nullptr);
        QQuickItem* panel = open_panel("readerLeadingPanel");
        if (tool == QLatin1String("jump")) {
            // The dialog returns the keyboard to what held it when it opened, here
            // a field that is gone with the panel.
            click_in_window(shown_named(panel, QStringLiteral("inspectorTab")).value(0));
            click_in_window(item_named(panel, QStringLiteral("goToSearchField")));
            click_in_window(item_named(panel, QStringLiteral("goToJumpButton")));
            QQuickItem* field = nullptr;
            QTRY_VERIFY((field = item_named(book_window_->contentItem(),
                                            QStringLiteral("goToJumpField"))) != nullptr &&
                        field->hasActiveFocus());
            press(Qt::Key_1, QStringLiteral("1"));
            press(Qt::Key_Return, QStringLiteral("\r"));
        } else {
            click_in_window(shown_named(panel, QStringLiteral("inspectorTab")).value(0));
            QQuickItem* field = item_named(panel, QStringLiteral("goToSearchField"));
            click_in_window(field);
            QVERIFY(field->hasActiveFocus());
            QVERIFY(field->setProperty("text", QStringLiteral("さがす")));
            press(Qt::Key_Return, QStringLiteral("\r"));
            QTRY_VERIFY(item_named(panel, QStringLiteral("goToSearchRow")) != nullptr);
            click_in_window(item_named(panel,
                                       tool == QLatin1String("close")
                                           ? QStringLiteral("inspectorCloseButton")
                                           : QStringLiteral("goToSearchRow")));
        }
    }
    QTRY_COMPARE(page_->property("activeTool").toString(), QString());
    // Past the panel's and the dialog's exit, which may move the keyboard too.
    QTest::qWait(600);
    space_turns_the_page();
}

void ReaderPresentationTest::open_word_card() {
    open_book_window(long_chapter(QStringLiteral("<span id='word'>") + kWord +
                                  QStringLiteral("</span>に行く。")),
                     QStringLiteral("次"));
    if (!QTest::currentTestFailed()) {
        look_up_the_word();
    }
}

void ReaderPresentationTest::look_up_the_word() {
    click_in_window(chapter_point(QStringLiteral("(() => { const range = document.createRange();"
                                                 " const text = document.getElementById('word')"
                                                 ".firstChild; range.setStart(text, 0);"
                                                 " range.setEnd(text, 1); return range; })()")));
    QQuickItem* surface = find("readerLookupSurface");
    QTRY_VERIFY_WITH_TIMEOUT(surface->isVisible(), 5000);
    QTRY_VERIFY(!surface->property("animating").toBool());
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(surface), kWord, 10000);
    click_in_window(surface->mapToScene(QPointF(surface->width() / 2, surface->height() - 12)));
    QTRY_VERIFY(surface->isAncestorOf(book_window_->activeFocusItem()));
}

// Escape closes the lookup, then the open tool, then the window, wherever the
// keyboard is.
void ReaderPresentationTest::escape_closes_the_topmost_surface() {
    const QString escape = QStringLiteral("\x1b");
    open_word_card();
    if (QTest::currentTestFailed()) {
        return;
    }
    QQuickItem* surface = find("readerLookupSurface");
    press(Qt::Key_Escape, escape);
    QTRY_VERIFY2(!surface->isVisible(), "Escape left the lookup open");
    QVERIFY(book_window_->isVisible());
    space_turns_the_page();

    for (const char* button : {"readerStatisticsButton", "readerGalleryButton"}) {
        give_the_chapter_the_keyboard();
        click_in_window(find(button));
        QTRY_VERIFY(!page_->property("activeTool").toString().isEmpty());
        press(Qt::Key_Escape, escape);
        QTRY_VERIFY2(page_->property("activeTool").toString().isEmpty(), button);
        QVERIFY(book_window_->isVisible());
        QTRY_VERIFY(niratan::test::click_shield_idle(book_window_->contentItem()));
    }

    press(Qt::Key_Escape, escape);
    QTRY_VERIFY2(!book_window_->isVisible(), "Escape left the reader open");
}

// Only the buttons stay: an image beneath their capsule opens beside it, and a
// click between two buttons does not reach it.
void ReaderPresentationTest::the_gallery_scrolls_beneath_the_window_buttons() {
    constexpr int kPictures = 12;
    QString images;
    for (int i = 0; i < kPictures; ++i) {
        images += QStringLiteral("<img src=\"%1.png\"/>").arg(i);
    }
    open_book_window(QStringLiteral("一") + images, QStringLiteral("二") + images, true, kPictures);
    if (QTest::currentTestFailed()) {
        return;
    }
    click_in_window(find("readerGalleryButton"));
    QQuickItem* gallery = find("readerGallery");
    QTRY_VERIFY(!shown_named(gallery, QStringLiteral("galleryThumbnail")).isEmpty());
    QVERIFY(niratan::test::wait_until_clickable(
        item_named(gallery, QStringLiteral("inspectorCloseButton"))));
    QQuickItem* title = item_named(gallery, QStringLiteral("inspectorTitle"));
    const double title_at_top = title->mapToScene(QPointF()).y();
    QVERIFY(title_at_top > 0);

    QQuickItem* minimize =
        item_named(book_window_->contentItem(), QStringLiteral("windowMinimizeButton"));
    const QPointF between =
        minimize->mapToScene(QPointF(minimize->width() + 1, minimize->height() / 2));
    const QPointF beside = between - QPointF(120, 0);
    const auto on_one_image = [&] {
        return std::ranges::any_of(shown_named(gallery, QStringLiteral("galleryThumbnail")),
                                   [&](QQuickItem* image) {
                                       return image->contains(image->mapFromScene(between)) &&
                                           image->contains(image->mapFromScene(beside));
                                   });
    };
    QVERIFY(!on_one_image());
    wheel(-3);
    QTRY_VERIFY(on_one_image());
    QTRY_VERIFY(title->mapToScene(QPointF(0, title->height())).y() < 0);

    const auto preview = [&] { return gallery->property("previewIndex").toInt(); };
    click_in_window(beside);
    QVERIFY(preview() >= 0);
    press(Qt::Key_Escape, QStringLiteral("\x1b"));
    QCOMPARE(preview(), -1);
    QTRY_VERIFY(!find("galleryPreview")->isVisible());
    QVERIFY2(on_one_image(), "the preview moved the images");
    click_in_window(between);
    QCOMPARE(preview(), -1);

    wheel(3);
    QTRY_COMPARE(title->mapToScene(QPointF()).y(), title_at_top);

    // The free top of the page is title bar.
    QSignalSpy moves(book_window_, SIGNAL(systemMoveRequested()));
    const QPoint bar(300, 15);
    QTest::mousePress(book_window_, Qt::LeftButton, Qt::NoModifier, bar);
    QTest::mouseMove(book_window_, bar + QPoint(40, 20));
    QTest::mouseRelease(book_window_, Qt::LeftButton, Qt::NoModifier, bar + QPoint(40, 20));
    QCOMPARE(moves.size(), 1);
}

// Tab goes round Close and every image, bringing each into view, and never to
// the page beneath.
void ReaderPresentationTest::tab_stays_in_the_gallery() {
    constexpr int kPictures = 12;
    QString images;
    for (int i = 0; i < kPictures; ++i) {
        images += QStringLiteral("<img src=\"%1.png\"/>").arg(i);
    }
    open_book_window(QStringLiteral("一") + images, QStringLiteral("二") + images, true, kPictures);
    if (QTest::currentTestFailed()) {
        return;
    }
    give_the_chapter_the_keyboard();
    click_in_window(find("readerGalleryButton"));
    QQuickItem* gallery = find("readerGallery");
    QTRY_VERIFY(!shown_named(gallery, QStringLiteral("galleryThumbnail")).isEmpty());
    QQuickItem* close = item_named(gallery, QStringLiteral("inspectorCloseButton"));
    QVERIFY(niratan::test::wait_until_clickable(close));

    const auto focused_image = [this] {
        const QQuickItem* item = book_window_->activeFocusItem();
        if (item == nullptr || item->objectName() != QLatin1String("galleryThumbnail")) {
            return -1;
        }
        const QVariant data = item->property("modelData");
        return (data.canConvert<QJSValue>() ? data.value<QJSValue>().toVariant() : data)
            .toMap()
            .value(QStringLiteral("index"))
            .toInt();
    };
    const auto in_view = [this] {
        const QQuickItem* item = book_window_->activeFocusItem();
        const QRectF box = item->mapRectToScene(item->boundingRect());
        return box.top() >= 0 && box.bottom() <= book_window_->height();
    };
    QTest::keyClick(book_window_, Qt::Key_Tab);
    QCOMPARE(book_window_->activeFocusItem(), close);
    for (int i = 0; i < 2 * kPictures; ++i) {
        QTest::keyClick(book_window_, Qt::Key_Tab);
        QTRY_COMPARE(focused_image(), i);
        QTRY_VERIFY2(in_view(), qPrintable(QString::number(i)));
    }
    QTest::keyClick(book_window_, Qt::Key_Tab);
    QCOMPARE(book_window_->activeFocusItem(), close);
    for (int i = 2 * kPictures - 1; i >= 0; --i) {
        QTest::keyClick(book_window_, Qt::Key_Backtab, Qt::ShiftModifier);
        QTRY_COMPARE(focused_image(), i);
        QTRY_VERIFY2(in_view(), qPrintable(QString::number(i)));
    }

    press(Qt::Key_Return, QStringLiteral("\r"));
    QCOMPARE(gallery->property("previewIndex").toInt(), 0);
    QTest::keyClick(book_window_, Qt::Key_Tab);
    QCOMPARE(book_window_->activeFocusItem(), find("galleryPreviewClose"));
    QTest::keyClick(book_window_, Qt::Key_Tab);
    QCOMPARE(book_window_->activeFocusItem(), find("galleryNext"));
    press(Qt::Key_Escape, QStringLiteral("\x1b"));
    press(Qt::Key_Escape, QStringLiteral("\x1b"));
    QTRY_COMPARE(page_->property("activeTool").toString(), QString());
    QTRY_COMPARE(book_window_->activeFocusItem(), page_);
}

void ReaderPresentationTest::a_looked_up_word_is_marked_until_the_card_closes() {
    auto settings = *saved_;
    settings.popup_action_bar = true;
    QVERIFY(apply_settings(settings));
    open_word_card();
    if (QTest::currentTestFailed()) {
        return;
    }
    const auto marked = [this] {
        return run_reader_javascript(
                   book_web_,
                   QStringLiteral("[...(CSS.highlights.get('hoshi-selection') ?? [])]"
                                  ".map(range => range.toString()).join('|')"))
            .toString();
    };
    QTRY_COMPARE(marked(), kWord);

    // Its own Close gives the keyboard back to the chapter.
    QQuickItem* surface = find("readerLookupSurface");
    click_in_window(item_named(surface, QStringLiteral("lookupCloseButton")));
    QTRY_VERIFY(!surface->isVisible());
    QTRY_COMPARE(marked(), QString());

    // A closed card held an empty document, which the mouse's Back button must
    // not bring back into the next one.
    QTRY_VERIFY(niratan::test::click_shield_idle(book_window_->contentItem()));
    look_up_the_word();
    click_in_window(surface->mapToScene(QPointF(surface->width() / 2, surface->height() - 12)),
                    Qt::BackButton);
    QTest::qWait(500);
    QCOMPARE(shown_expression(surface), kWord);
    press(Qt::Key_Escape, QStringLiteral("\x1b"));
    QTRY_VERIFY(!surface->isVisible());
    space_turns_the_page();
}

// Next on the last page is the only sign that the last page was read, since a
// page's own progress counts what lies before it. The book reopens there.
void ReaderPresentationTest::turning_past_the_last_page_finishes_the_book() {
    open_book_window(QStringLiteral("序"), long_chapter(QStringLiteral("終章")));
    if (QTest::currentTestFailed()) {
        return;
    }
    reader_->goToChapter(1);
    QTRY_VERIFY_WITH_TIMEOUT(!reader_->restoring(), 10000);
    int last = -1;
    for (int page = 0; page < 30 && reader_->progress() < 1.0; ++page) {
        last = chapter_scroll();
        press(Qt::Key_Space, QStringLiteral(" "));
        QTest::qWait(100);
    }
    QVERIFY(last > 0);
    QCOMPARE(reader_->progress(), 1.0);
    // A late report of the page's own progress does not take the end back.
    QCOMPARE(chapter_scroll(), last);
    QTest::qWait(200);
    QCOMPARE(reader_->progress(), 1.0);

    const QString folder = reader_->book_folder();
    book_window_->close();
    reader_->closeBook();
    const auto bookmark = niratan::books::BookStorage(niratan::storage::data_root())
                              .load_bookmark(folder.toStdString());
    QVERIFY(bookmark.has_value());
    QCOMPARE(bookmark->progress, 1.0);
    QVERIFY(reader_->openBook(folder));
    book_window_->show();
    QVERIFY(QTest::qWaitForWindowExposed(book_window_));
    QTRY_VERIFY_WITH_TIMEOUT(!reader_->restoring(), 10000);
    QCOMPARE(chapter_scroll(), last);
    QCOMPARE(reader_->progress(), 1.0);
}

void ReaderPresentationTest::closing_the_window_pauses_the_audiobook() {
    open_book_window(QStringLiteral("あいうえおかきくけこ"), QStringLiteral("次"));
    if (QTest::currentTestFailed()) {
        return;
    }
    SasayakiViewModel* player = nullptr;
    load_matched_audio(player);
    QVERIFY(player != nullptr);
    player->togglePlayback();
    QTRY_VERIFY_WITH_TIMEOUT(player->playing(), 10000);
    QTRY_VERIFY(player->position() > 0.2);
    book_window_->close();
    QTRY_VERIFY2(!player->playing(), "the audiobook played on without its window");

    // A pause for a lookup ends with the window as well, so closing a later
    // lookup does not start the audiobook.
    book_window_->show();
    QVERIFY(QTest::qWaitForWindowActive(book_window_));
    player->togglePlayback();
    QTRY_VERIFY_WITH_TIMEOUT(player->playing(), 10000);
    open_lookup();
    QTRY_VERIFY(!player->playing());
    book_window_->close();
    book_window_->show();
    QVERIFY(QTest::qWaitForWindowActive(book_window_));
    open_lookup();
    press(Qt::Key_Escape, QStringLiteral("\x1b"));
    QTRY_VERIFY(!find("readerLookupSurface")->isVisible());
    QTest::qWait(300);
    QVERIFY2(!player->playing(), "closing a lookup started the audiobook");
    book_window_->close();
    QFile::remove(QString::fromStdString(niratan::storage::data_root().string()) +
                  QStringLiteral("/Books/") + reader_->book_folder() +
                  QStringLiteral("/sasayaki_playback.json"));
}

void ReaderPresentationTest::the_context_menu_acts_on_selected_text_only() {
    open_book_window(long_chapter(QStringLiteral("序章")), QStringLiteral("次"));
    if (QTest::currentTestFailed()) {
        return;
    }
    const auto menu_items = [this] {
        QStringList texts;
        for (QQuickItem* item : niratan::test::visual_items(book_window_->contentItem())) {
            if (item->inherits("QQuickMenuItem") && shown(item)) {
                texts.append(item->property("text").toString());
            }
        }
        return texts;
    };
    const QPointF paragraph = chapter_point(QStringLiteral("document.querySelectorAll('p')[1]"));
    click_in_window(paragraph, Qt::RightButton);
    QTest::qWait(500);
    QCOMPARE(menu_items(), QStringList());

    QVERIFY(run_reader_javascript(book_web_,
                                  QStringLiteral("getSelection().selectAllChildren("
                                                 "document.querySelectorAll('p')[1]); 1"))
                .isValid());
    click_in_window(paragraph, Qt::RightButton);
    QTRY_VERIFY(menu_items().contains(QStringLiteral("Copy")));
}

// The panel is made anew for every visit; the page keeps where the last one
// left off until another book opens.
void ReaderPresentationTest::go_to_reopens_on_its_last_tab_and_search() {
    open_book_window(long_chapter(QStringLiteral("さがすことば")),
                     long_chapter(QStringLiteral("終章")));
    if (QTest::currentTestFailed()) {
        return;
    }
    const auto open_go_to = [this]() -> QQuickItem* {
        QQuickItem* button = find("readerGoToButton");
        if (!niratan::test::wait_until_clickable(button)) {
            return nullptr;
        }
        click_in_window(button);
        return QTest::qWaitFor([this] { return open_panel("readerLeadingPanel") != nullptr; })
            ? open_panel("readerLeadingPanel")
            : nullptr;
    };
    const auto selected_tab = [](QQuickItem* panel) {
        const auto tabs = shown_named(panel, QStringLiteral("inspectorTab"));
        return std::ranges::find_if(
                   tabs, [](QQuickItem* tab) { return tab->property("selected").toBool(); }) -
            tabs.begin();
    };
    QQuickItem* panel = open_go_to();
    QVERIFY(panel != nullptr);
    QCOMPARE(selected_tab(panel), 1);
    click_in_window(shown_named(panel, QStringLiteral("inspectorTab")).value(0));
    QQuickItem* field = item_named(panel, QStringLiteral("goToSearchField"));
    click_in_window(field);
    QVERIFY(field->setProperty("text", QStringLiteral("さがす")));
    press(Qt::Key_Return, QStringLiteral("\r"));
    QTRY_VERIFY(item_named(panel, QStringLiteral("goToSearchRow")) != nullptr);
    click_in_window(item_named(panel, QStringLiteral("goToSearchRow")));
    QTRY_VERIFY(!find("readerLeadingPanel")->isVisible());
    QTRY_VERIFY(!reader_->restoring());

    QSignalSpy searches(reader_, &ReaderViewModel::searchChanged);
    panel = open_go_to();
    QVERIFY(panel != nullptr);
    QCOMPARE(selected_tab(panel), 0);
    QCOMPARE(item_named(panel, QStringLiteral("goToSearchField"))->property("text").toString(),
             QStringLiteral("さがす"));
    QTRY_VERIFY(item_named(panel, QStringLiteral("goToSearchRow")) != nullptr);
    QCOMPARE(searches.size(), 0);
    press(Qt::Key_Escape, QStringLiteral("\x1b"));
    QTRY_VERIFY(!find("readerLeadingPanel")->isVisible());

    QVERIFY(reader_->openBook(folder_));
    complete_restore(*reader_);
    panel = open_go_to();
    QVERIFY(panel != nullptr);
    QCOMPARE(selected_tab(panel), 1);
    QCOMPARE(item_named(panel, QStringLiteral("goToSearchField"))->property("text").toString(),
             QString());
}

void ReaderPresentationTest::wheel(int notches) {
    static const QElapsedTimer clock = [] {
        QElapsedTimer started;
        started.start();
        return started;
    }();
    const QPointF point(400, 380);
    QWheelEvent event(point, book_window_->mapToGlobal(point), QPoint(), QPoint(0, 120 * notches),
                      Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    // Milliseconds of the monotonic clock, as a compositor stamps them.
    event.setTimestamp(static_cast<quint64>(clock.msecsSinceReference() + clock.elapsed()));
    QCoreApplication::sendEvent(book_window_, &event);
}

void ReaderPresentationTest::the_wheel_saves_its_place_and_the_end_data() {
    QTest::addColumn<bool>("vertical");
    QTest::newRow("vertical") << true;
    QTest::newRow("horizontal") << false;
}

// Quick notches leave the place saved that they ended on, and the notch past
// the last chapter finishes the book for good, whatever the scrolling before
// it still reports.
void ReaderPresentationTest::the_wheel_saves_its_place_and_the_end() {
    QFETCH(bool, vertical);
    auto settings = *saved_;
    settings.continuous_mode = true;
    QVERIFY(apply_settings(settings));
    const QString text = long_chapter(QStringLiteral("序章"));
    open_book_window(text, text, vertical);
    if (QTest::currentTestFailed()) {
        return;
    }
    reader_->goToChapter(1);
    QTRY_VERIFY_WITH_TIMEOUT(!reader_->restoring(), 10000);
    QTest::qWait(600);
    for (int notch = 0; notch < 9; ++notch) {
        wheel(-1);
        QTest::qWait(60);
    }
    QTest::qWait(700);
    QVERIFY(reader_->chapter_progress() > 0.0);
    QCOMPARE(run_reader_javascript(book_web_, QStringLiteral("hoshiReader.calculateProgress()"))
                 .toDouble(),
             reader_->chapter_progress());

    QTest::qWait(300);
    for (int notch = 0; notch < 120; ++notch) {
        wheel(-1);
        QTest::qWait(20);
    }
    QTRY_VERIFY(
        !run_reader_javascript(book_web_, QStringLiteral("hoshiReader.canScroll(true)")).toBool());
    QTest::qWait(270);
    wheel(-1);
    QTRY_COMPARE(reader_->progress(), 1.0);
    QTest::qWait(900);
    QCOMPARE(reader_->progress(), 1.0);
}

void ReaderPresentationTest::a_continuous_book_reads_through_its_chapters_data() {
    QTest::addColumn<bool>("vertical");
    QTest::addColumn<bool>("clicked");
    QTest::newRow("vertical") << true << false;
    QTest::newRow("vertical after a click in the text") << true << true;
    QTest::newRow("horizontal") << false << false;
    QTest::newRow("horizontal after a click in the text") << false << true;
}

// Keys and the wheel scroll through a chapter and past its ends, whichever way
// the text runs, and the book reopens where it was left.
void ReaderPresentationTest::a_continuous_book_reads_through_its_chapters() {
    QFETCH(bool, vertical);
    QFETCH(bool, clicked);
    auto settings = *saved_;
    settings.continuous_mode = true;
    QVERIFY(apply_settings(settings));
    const QString text = long_chapter(QStringLiteral("序章"));
    open_book_window(text, text, vertical);
    if (QTest::currentTestFailed()) {
        return;
    }
    const auto read_on = [&](auto&& step, int chapter) {
        int steps = 0;
        int position = chapter_scroll();
        while (reader_->chapter_index() != chapter && steps < 60) {
            step();
            ++steps;
            // A step moves the text or, at the chapter's end, the chapter.
            if (!QTest::qWaitFor(
                    [&] {
                        return reader_->chapter_index() == chapter || chapter_scroll() != position;
                    },
                    3000)) {
                return -1;
            }
            QTest::qWait(300);
            position = chapter_scroll();
        }
        return QTest::qWaitFor([this] { return !reader_->restoring(); }, 10000) ? steps : -1;
    };
    if (clicked) {
        click_in_window(QPointF(400, 380));
        QTRY_VERIFY(book_web_->hasActiveFocus());
    }

    const int pages = read_on([this] { press(Qt::Key_Space, QStringLiteral(" ")); }, 1);
    QVERIFY2(pages > 2 && pages < 20, qPrintable(QString::number(pages)));
    QCOMPARE(chapter_scroll(), 0);
    if (clicked) {
        click_in_window(QPointF(400, 380));
        QTRY_VERIFY(book_web_->hasActiveFocus());
    }
    QCOMPARE(read_on([this] { press(Qt::Key_PageUp); }, 0), 1);
    const int end = chapter_scroll();
    QVERIFY(end > 0);

    // It opens on its last line, a few notches of margin before its end.
    const int notches = read_on([&] { wheel(-1); }, 1);
    QVERIFY2(notches >= 1 && notches <= 4, qPrintable(QString::number(notches)));
    QCOMPARE(read_on([&] { wheel(1); }, 0), 1);
    QCOMPARE(chapter_scroll(), end);
    // Notches in quick succession are one movement, which ends with the chapter.
    wheel(6);
    QTRY_VERIFY(chapter_scroll() < end);
    for (int notch = 0; notch < 40; ++notch) {
        wheel(-1);
        QTest::qWait(20);
    }
    QTest::qWait(400);
    QCOMPARE(reader_->chapter_index(), 0);
    QVERIFY(chapter_scroll() >= end);
    QCOMPARE(run_reader_javascript(book_web_, QStringLiteral("hoshiReader.canScroll(true)")),
             QVariant(false));

    press(Qt::Key_Left);
    press(Qt::Key_Left);
    QTRY_VERIFY(chapter_scroll() < end);
    QTRY_VERIFY(reader_->chapter_progress() > 0.1 && reader_->chapter_progress() < 0.9);
    const double progress = reader_->chapter_progress();
    const QString first_shown =
        QStringLiteral("[...document.querySelectorAll('p')].findIndex(p => {"
                       " const rect = p.getBoundingClientRect();"
                       " return %1; })")
            .arg(vertical ? QStringLiteral("rect.left < innerWidth - 1")
                          : QStringLiteral("rect.bottom > 1"));
    const int paragraph = run_reader_javascript(book_web_, first_shown).toInt();
    QVERIFY(paragraph > 0);
    const QString folder = reader_->book_folder();
    book_window_->close();
    reader_->closeBook();
    QVERIFY(reader_->openBook(folder));
    book_window_->show();
    QVERIFY(QTest::qWaitForWindowExposed(book_window_));
    QTRY_VERIFY_WITH_TIMEOUT(!reader_->restoring(), 10000);
    QCOMPARE(reader_->chapter_progress(), progress);
    QCOMPARE(run_reader_javascript(book_web_, first_shown).toInt(), paragraph);
}

void ReaderPresentationTest::open_image_book_window() {
    book_engine_ = std::make_unique<QQmlApplicationEngine>();
    book_window_ = open_reader_window(*book_engine_, {});
    QVERIFY(book_window_ != nullptr);
    book_web_ = item_named(book_window_->contentItem(), QStringLiteral("readerWeb"));
    QVERIFY(book_web_ != nullptr);
    page_ = book_web_->parentItem();
}

void ReaderPresentationTest::the_title_strip_moves_the_window_over_every_tool_data() {
    QTest::addColumn<QString>("button");
    QTest::addColumn<bool>("click_closes");
    QTest::newRow("beside Appearance") << "readerAppearanceButton" << true;
    // The strip crosses this panel's own top.
    QTest::newRow("over Go to") << "readerGoToButton" << false;
    QTest::newRow("the Gallery") << "readerGalleryButton" << false;
    QTest::newRow("a Gallery preview") << "galleryThumbnail" << false;
}

// A drag moves the window and leaves the tool open; a click is still the
// surface's own.
void ReaderPresentationTest::the_title_strip_moves_the_window_over_every_tool() {
    QFETCH(QString, button);
    QFETCH(bool, click_closes);
    open_image_book_window();
    if (QTest::currentTestFailed()) {
        return;
    }
    const QPoint strip(150, 20);
    QVERIFY(niratan::test::drag_moves_window(book_window_, strip));

    QQuickItem* gallery = find("readerGallery");
    if (button == QLatin1String("galleryThumbnail")) {
        click_in_window(find("readerGalleryButton"));
        QTRY_VERIFY(!shown_named(gallery, button).isEmpty());
        click_in_window(shown_named(gallery, button).constFirst());
        QTRY_COMPARE(gallery->property("previewIndex").toInt(), 0);
    } else {
        click_in_window(find(qPrintable(button)));
    }
    const QString tool = page_->property("activeTool").toString();
    QVERIFY(!tool.isEmpty());
    if (tool == QLatin1String("goTo")) {
        QVERIFY(niratan::test::wait_until_clickable(
            item_named(find("readerLeadingPanel"), QStringLiteral("inspectorCloseButton"))));
    }
    QVERIFY(niratan::test::drag_moves_window(book_window_, strip));
    QCOMPARE(page_->property("activeTool").toString(), tool);

    click_in_window(QPointF(strip));
    QCOMPARE(page_->property("activeTool").toString().isEmpty(), click_closes);
}

// A window manager may keep the release of the button that dragged the window.
void ReaderPresentationTest::a_drag_without_a_release_leaves_the_next_press_alone() {
    open_image_book_window();
    if (QTest::currentTestFailed()) {
        return;
    }
    const QPoint strip(150, 20);
    QVERIFY(niratan::test::drag_moves_window(book_window_, strip, false));
    QVERIFY(niratan::test::drag_moves_window(book_window_, strip, false));
    click_in_window(find("readerAppearanceButton"));
    QCOMPARE(page_->property("activeTool").toString(), QStringLiteral("appearance"));
}

int main(int argc, char* argv[]) {
    niratan::ui::register_popup_url_schemes();
    niratan::ui::register_reader_url_schemes();
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    niratan::test::configure_qml_test_app();

    ReaderPresentationTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_reader_presentation.moc"
