// SPDX-License-Identifier: GPL-3.0-or-later
//
// The opened reader page, following NativeMac/NativeReaderView.swift
// (NativeReaderView.body: the full-size NativeReaderWebView, onTapOutside,
// the side-panel dismiss overlay, nativeTopInfoOverlay,
// nativeBottomInfoOverlay, nativeBottomControls, toggleSidePanel,
// isSidePanelOpen, updateReaderContentCoverage, the .gallery overlay;
// NativeReaderSidePanel, NativeReaderGlassIconButton),
// NativeMac/NativeReaderInspector.swift (NativeReaderInspectorHeader,
// NativeReaderInspectorTabBar, NativeReaderEscapeDismissal),
// Features/Reader/StatisticsView.swift (ReaderStatisticsContentView.body,
// sessionHero, bookProgress, historyTable), Features/Reader/Search/ReaderGoToView.swift
// (body, bookSummary, ReaderGoToTab, chaptersTab, searchTab, the Jump to and
// Invalid input alerts), Features/Reader/Gallery/GalleryView.swift,
// Features/Sasayaki/SasayakiSheet.swift, and the Appearance inspector
// (NativeReaderView.body `.appearance` branch -> NativeReaderInspectorHeader +
// NativeSettingsDetailView(.appearance) -> Features/Settings/AppearanceView
// nativeAppearanceContent).
//
// The registered ReaderPage is created inside a window around a book imported
// into a temporary data root (two chapters of ten and eleven characters, the
// first showing one image), with a one-entry dictionary for the lookup case
// and a silent WAV for Sasayaki playback. The empty-gallery case opens the
// text-only epub_fixture.h book instead. The web view never loads the chapter (no reader://
// handler is installed), so the test answers each restore itself, as the page's script would, and
// sends the bridge messages the script sends.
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
//   dialogs goToJumpDialog with goToJumpField, and goToInvalidDialog.
// - Appearance: the full settings form (objectName "settings-appearance")
//   below inspectorTitle, with the Theme, Text, Layout, Display and Popup
//   cards and their rows. Statistics: statTile (Rectangle). Sasayaki: sasayakiInspector,
//   sasayakiPlaybackHeader, sasayakiSettingsContent.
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

#include <QFile>
#include <QFont>
#include <QGuiApplication>
#include <QHash>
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
#include <QPointer>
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
#include "../support/quick_items.h"
#include "../support/qml_test_app.h"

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

// A kit SegmentedPicker segment with the given title.
QQuickItem* shown_segment(QQuickItem* item, const QString& text) {
    if (item->objectName() == QStringLiteral("segment") &&
        item->property("text").toString() == text && shown(item)) {
        return item;
    }
    for (QQuickItem* child : item->childItems()) {
        if (QQuickItem* found = shown_segment(child, text)) {
            return found;
        }
    }
    return nullptr;
}

bool contains_control(QQuickItem* item) {
    for (QQuickItem* child : item->childItems()) {
        if (child->inherits("QQuickControl") || child->inherits("QQuickTextInput") ||
            contains_control(child)) {
            return true;
        }
    }
    return false;
}

bool has_type(QQuickItem* item, const char* prefix) {
    if (item->isVisible() &&
        QString::fromLatin1(item->metaObject()->className()).startsWith(QLatin1String(prefix))) {
        return true;
    }
    for (QQuickItem* child : item->childItems()) {
        if (has_type(child, prefix)) {
            return true;
        }
    }
    return false;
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

void collect_shown_controls(QQuickItem* item, QList<QQuickItem*>& controls) {
    if (!shown(item)) {
        return;
    }
    if (item->inherits("QQuickControl") || item->inherits("QQuickTextInput")) {
        controls.append(item);
    }
    for (QQuickItem* child : item->childItems()) {
        collect_shown_controls(child, controls);
    }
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

    void web_view_fills_the_reader();
    void web_view_fills_the_minimum_window();
    void focus_mode_hides_the_chrome();
    void history_controls_follow_targets_and_focus_mode();
    void tap_outside_dismisses_a_lookup_first();
    void lookup_popup_is_a_card();
    void sasayaki_controls_replace_the_action_bar();
    void play_cue_from_its_own_start();
    void lookup_popup_fits_the_reader();
    void top_info_shows_title_and_progress();
    void top_info_hides_disabled_lines();
    void bottom_info_takes_progress_when_not_at_top();
    void trailing_buttons_follow_settings();
    void tracking_button_toggles_tracking();
    void one_tool_at_a_time();
    void outside_tap_closes_the_panel_only();
    void right_click_beside_a_panel_stays_off_the_chapter();
    void escape_closes_the_panel_with_web_focus();
    void closing_panel_keeps_content_and_passes_clicks();
    void open_panel_follows_resize_without_lag();
    void inspector_header();
    void go_to_summary_and_tabs();
    void go_to_chapter_row_jumps_and_closes();
    void go_to_search_result_jumps_and_closes();
    void go_to_highlight_jumps_and_deletes();
    void go_to_jump_dialog();
    void appearance_panel_hosts_the_settings_form();
    void side_panel_contains_wheel_input_data();
    void side_panel_contains_wheel_input();
    void side_panel_takes_keys_from_the_chapter();
    void side_panel_covers_the_tool_buttons();
    void stored_padding_reaches_the_reader_document();
    void padding_setters_use_swift_ranges();
    void statistics_panel_keeps_the_tracking_context();
    void gallery_covers_the_reader();
    void gallery_keeps_input_from_the_reader();
    void gallery_without_images();
    void sasayaki_button_opens_its_inspector();
    void sasayaki_settings_sliders_write_the_player();
    void playback_toggle_follows_audio();
    void disabled_tools_are_hidden();
    void reading_progress_ignores_script_and_style_data();
    void reading_progress_ignores_script_and_style();
    void backward_wheel_restores_last_page_data();
    void backward_wheel_restores_last_page();
    void an_unscripted_chapter_is_revealed_by_the_host();
    void a_stalled_restore_still_completes();
    void the_back_button_keeps_the_chapter();
    void history_link_wiring();
    void a_word_in_a_popup_looks_it_up_in_place();
    void a_selection_at_a_middle_step_drops_the_forward_steps();
    void back_and_forward_restore_each_step();
    void a_nested_step_keeps_the_card_layout();
    void chevrons_follow_the_popup_history();
    void chevrons_stay_whole_beside_the_sasayaki_controls();
    void a_nested_step_keeps_the_root_cue_controls();
    void a_tap_on_no_word_keeps_the_step_and_outside_closes_the_card();

   private:
    bool apply_settings(const niratan::profiles::ReaderProfileSettings& settings);
    bool create_page(int width, int height);
    void resize(int width, int height);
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
    void make_popup_history(QQuickItem* surface);
    QString shown_expression(QQuickItem* surface);
    void load_matched_audio(SasayakiViewModel*& player);
    QObject* find_object(const char* name) const;
    QVariant run_reader_javascript(QQuickItem* web, const QString& script);
    // Opens the book at source in a real ReaderWindow; the caller installs the
    // reader:// handler and keeps it alive for the window's lifetime.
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
};

void ReaderPresentationTest::initTestCase() {
    QVERIFY(data_root_.isValid());
    QVERIFY(write_global_settings(true, true));
    reader_ = ReaderViewModel::instance(0);
    QVERIFY(apply_settings(base_settings()));
    QVERIFY(install_dictionary(std::filesystem::path(data_root_.path().toStdString())));

    const QString source = data_root_.path() + QStringLiteral("/reader.epub");
    QVERIFY(write_book(source.toStdString()));
    QVERIFY(reader_->importAndOpen(QUrl::fromLocalFile(source)));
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
    QTest::qWait(50);
    return true;
}

void ReaderPresentationTest::resize(int width, int height) {
    window_->resize(width, height);
    page_->setSize(QSizeF(width, height));
    QTest::qWait(50);
}

QQuickItem* ReaderPresentationTest::find(const char* name) const {
    return item_named(page_, QString::fromLatin1(name));
}

QObject* ReaderPresentationTest::find_object(const char* name) const {
    return page_->findChild<QObject*>(QString::fromLatin1(name));
}

void ReaderPresentationTest::click(QQuickItem* item) {
    QVERIFY(item != nullptr);
    click_at(item->mapToScene(QPointF(item->width() / 2, item->height() / 2)));
}

void ReaderPresentationTest::click_at(QPointF point) {
    QTest::mouseClick(window_.get(), Qt::LeftButton, Qt::NoModifier, point.toPoint());
    QTest::qWait(30);
}

bool ReaderPresentationTest::open_tool(const char* button, const char* tool) {
    QQuickItem* control = find(button);
    if (!shown(control)) {
        qWarning("%s is not shown", button);
        return false;
    }
    click_at(control->mapToScene(QPointF(control->width() / 2, control->height() / 2)));
    const bool opened = QTest::qWaitFor(
        [&] { return page_->property("activeTool").toString() == QString::fromLatin1(tool); });
    // NativeReaderView animates the panel with .smooth(duration: 0.22).
    QTest::qWait(300);
    return opened;
}

QQuickItem* ReaderPresentationTest::open_panel(const char* name) const {
    QQuickItem* panel = find(name);
    return shown(panel) ? panel : nullptr;
}

// NativeReaderView.handleSelection's textSelected message with the fixture
// dictionary word at normalized offset 0, which is the first cue's start.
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

// NativeReaderView.body: the web view takes the whole GeometryReader; no
// header, back control, font buttons or progress bars take rows.
void ReaderPresentationTest::web_view_fills_the_reader() {
    QQuickItem* web = find("readerWeb");
    QVERIFY(web != nullptr);
    QCOMPARE(web->mapRectToItem(page_, QRectF(0, 0, web->width(), web->height())),
             QRectF(0, 0, 1100, 760));
    QVERIFY(!has_type(page_, "PageHeader"));
    QVERIFY(!has_type(page_, "ReaderProgress"));
    QVERIFY(!has_type(page_, "QQuickProgressBar"));
    const QStringList texts = shown_texts(page_);
    QVERIFY(!texts.contains(QStringLiteral("A+")));
    QVERIFY(!texts.contains(QStringLiteral("A-")));
}

void ReaderPresentationTest::web_view_fills_the_minimum_window() {
    resize(720, 520);
    QQuickItem* web = find("readerWeb");
    QVERIFY(web != nullptr);
    QCOMPARE(web->mapRectToItem(page_, QRectF(0, 0, web->width(), web->height())),
             QRectF(0, 0, 720, 520));

    QVERIFY(open_tool("readerAppearanceButton", "appearance"));
    QQuickItem* panel = open_panel("readerTrailingPanel");
    QVERIFY(panel != nullptr);
    const QRectF frame = panel->mapRectToItem(page_, QRectF(0, 0, panel->width(), panel->height()));
    // 720 * 0.32 falls below the 320 floor of the trailing inspector width.
    QCOMPARE(frame, QRectF(720 - 12 - 320, 12, 320, 520 - 24));
    QCOMPARE(web->mapRectToItem(page_, QRectF(0, 0, web->width(), web->height())),
             QRectF(0, 0, 720, 520));

    for (const char* name : {"readerGoToButton", "readerAppearanceButton", "readerGalleryButton"}) {
        QQuickItem* button = find(name);
        QVERIFY2(shown(button), name);
        const QRectF rect =
            button->mapRectToItem(page_, QRectF(0, 0, button->width(), button->height()));
        QVERIFY2(rect.left() >= 0 && rect.right() <= 720 && rect.bottom() <= 520, name);
    }
}

// onTapOutside without a popup toggles focus mode; focus mode removes the
// top and bottom overlays and their hit targets, and the chapter keeps its
// size.
void ReaderPresentationTest::focus_mode_hides_the_chrome() {
    QQuickItem* web = find("readerWeb");
    QVERIFY(web != nullptr);
    QCOMPARE(page_->property("focusMode").toBool(), false);
    QVERIFY(shown(find("readerTopInfo")));
    QVERIFY(shown(find("readerBottomControls")));
    QQuickItem* go_to = find("readerGoToButton");
    QVERIFY(shown(go_to));
    const QPointF go_to_centre =
        go_to->mapToScene(QPointF(go_to->width() / 2, go_to->height() / 2));

    send(*reader_, QStringLiteral("tapOutside"), {{"token", revision(*reader_)}});
    QTRY_COMPARE(page_->property("focusMode").toBool(), true);
    QTest::qWait(300);
    QVERIFY(!shown(find("readerTopInfo")));
    QVERIFY(!shown(find("readerBottomControls")));
    QCOMPARE(web->mapRectToItem(page_, QRectF(0, 0, web->width(), web->height())),
             QRectF(0, 0, 1100, 760));
    click_at(go_to_centre);
    QCOMPARE(page_->property("activeTool").toString(), QString());

    send(*reader_, QStringLiteral("tapOutside"), {{"token", revision(*reader_)}});
    QTRY_COMPARE(page_->property("focusMode").toBool(), false);
    QTRY_VERIFY(shown(find("readerTopInfo")));
    QVERIFY(shown(find("readerBottomControls")));
}

// nativeBottomControls: Back sits on the leading side and Forward before the
// trailing tools, independently shown only while their target resolves.
// Focus mode hides the whole bottom overlay; leaving it restores the controls.
void ReaderPresentationTest::history_controls_follow_targets_and_focus_mode() {
    reader_->closeBook();
    QVERIFY(reader_->openBook(folder_));
    complete_restore(*reader_);
    reader_->updateChapterProgress(0.4);

    QQuickItem* back = find("readerBackButton");
    QQuickItem* forward = find("readerForwardButton");
    QVERIFY(back != nullptr);
    QVERIFY(forward != nullptr);
    QVERIFY(!shown(back));
    QVERIFY(!shown(forward));

    reader_->goToContentsEntry(1, QString());
    complete_restore(*reader_);
    QTRY_VERIFY(shown(back));
    QVERIFY(!shown(forward));
    QCOMPARE(back->property("text").toString(), QStringLiteral("4"));

    click(back);
    if (reader_->restoring()) {
        complete_restore(*reader_);
    }
    QTRY_COMPARE(reader_->chapter_index(), 0);
    QCOMPARE(reader_->chapter_progress(), 0.4);
    QTRY_VERIFY(!shown(back));
    QTRY_VERIFY(shown(forward));
    QCOMPARE(forward->property("text").toString(), QStringLiteral("10"));

    send(*reader_, QStringLiteral("tapOutside"), {{"token", revision(*reader_)}});
    QTRY_COMPARE(page_->property("focusMode").toBool(), true);
    QTest::qWait(300);
    QVERIFY(!shown(forward));

    send(*reader_, QStringLiteral("tapOutside"), {{"token", revision(*reader_)}});
    QTRY_COMPARE(page_->property("focusMode").toBool(), false);
    QTRY_VERIFY(shown(forward));
    click(forward);
    if (reader_->restoring()) {
        complete_restore(*reader_);
    }
    QTRY_COMPARE(reader_->chapter_index(), 1);
    QCOMPARE(reader_->chapter_progress(), 0.0);
}

// onTapOutside with a popup closes the popup only; a text selection never
// toggles focus.
void ReaderPresentationTest::tap_outside_dismisses_a_lookup_first() {
    QQuickItem* surface = find("readerLookupSurface");
    QVERIFY(surface != nullptr);
    QVERIFY(!surface->isVisible());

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
    QTRY_VERIFY(surface->isVisible());
    QCOMPARE(page_->property("focusMode").toBool(), false);

    send(*reader_, QStringLiteral("tapOutside"), {{"token", revision(*reader_)}});
    QTRY_VERIFY(!surface->isVisible());
    QCOMPARE(page_->property("focusMode").toBool(), false);
}

// PopupView.body: an opaque card of Theme.popupBackground with a rounded
// corner and a 1 px hairline of textPrimary at 20%; PopupView.actionBar draws
// the close in a single bar. The surface itself is never translucent. The
// corner is the theme's lookupRadius, which matches the other floating
// panels where Swift draws 8: the owner asked for one radius across them.
void ReaderPresentationTest::lookup_popup_is_a_card() {
    auto settings = base_settings();
    settings.popup_action_bar = true;
    QVERIFY(apply_settings(settings));
    QTest::qWait(50);

    QQuickItem* surface = find("readerLookupSurface");
    QVERIFY(surface != nullptr);
    QVERIFY(!surface->isVisible());
    open_lookup();
    QVERIFY(shown(surface));
    QObject* theme =
        engine_.singletonInstance<QObject*>(QStringLiteral("Niratan"), QStringLiteral("Theme"));
    QVERIFY(theme != nullptr);
    QVERIFY(theme->property("lookupRadius").toReal() > 0);
    QCOMPARE(surface->property("radius").toReal(), theme->property("lookupRadius").toReal());
    QObject* border = surface->property("border").value<QObject*>();
    QVERIFY(border != nullptr);
    QCOMPARE(border->property("width").toReal(), 1.0);
    QCOMPARE(surface->property("opacity").toReal(), 1.0);

    QQuickItem* bar = item_named(surface, QStringLiteral("lookupActionBar"));
    QVERIFY2(shown(bar), "the action bar is not shown");
    QList<QQuickItem*> closes = items_named(surface, QStringLiteral("lookupCloseButton"));
    QCOMPARE(closes.size(), qsizetype(1));
    QVERIFY(shown(closes.front()));
    QVERIFY(closes.front()
                ->mapRectToItem(surface,
                                QRectF(0, 0, closes.front()->width(), closes.front()->height()))
                .center()
                .x() > surface->width() / 2);

    click(closes.front());
    QTRY_VERIFY(!surface->isVisible());
}

// PopupView.sasayakiControls(for:includesActionBar:): one row of replay,
// play/pause and jump replaces the action bar; with the bar on, Close sits in
// the same row rather than a second stacked bar.
void ReaderPresentationTest::sasayaki_controls_replace_the_action_bar() {
    auto settings = base_settings();
    settings.popup_action_bar = true;
    QVERIFY(apply_settings(settings));

    SasayakiViewModel* player = nullptr;
    load_matched_audio(player);
    QVERIFY(player != nullptr);

    QQuickItem* surface = find("readerLookupSurface");
    QVERIFY(surface != nullptr);
    open_lookup();

    QQuickItem* controls = item_named(surface, QStringLiteral("lookupSasayakiControls"));
    QVERIFY2(shown(controls), "the Sasayaki controls are not shown");
    QQuickItem* replay = item_named(surface, QStringLiteral("lookupSasayakiReplay"));
    QQuickItem* playback = item_named(surface, QStringLiteral("lookupSasayakiPlayback"));
    QQuickItem* jump = item_named(surface, QStringLiteral("lookupSasayakiJump"));
    QVERIFY(shown(replay));
    QVERIFY(shown(playback));
    QVERIFY(shown(jump));

    QQuickItem* bar = item_named(surface, QStringLiteral("lookupActionBar"));
    QVERIFY(shown(bar));
    QCOMPARE(controls->mapToScene(QPointF()).y(), bar->mapToScene(QPointF()).y());

    click(playback);
    QTRY_VERIFY_WITH_TIMEOUT(player->playing(), 10000);
    click(playback);
    QTRY_VERIFY(!player->playing());
    click(replay);
    QTRY_VERIFY_WITH_TIMEOUT(player->playing(), 10000);

    // At the default 320 px width the centred row leaves Close its whole hit
    // area: a click on Close's leading edge closes without jumping.
    QQuickItem* close = item_named(surface, QStringLiteral("lookupCloseButton"));
    QVERIFY(shown(close));
    const auto scene_rect = [](QQuickItem* item) {
        return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
    };
    for (QQuickItem* control : {replay, playback, jump}) {
        QVERIFY2(!scene_rect(control).intersects(scene_rect(close)),
                 qPrintable(control->objectName()));
    }
    click(playback);
    QTRY_VERIFY(!player->playing());
    const QRectF close_rect = scene_rect(close);
    click_at(QPointF(close_rect.left() + 2, close_rect.center().y()));
    QTRY_VERIFY(!surface->isVisible());
    QTest::qWait(300);
    QVERIFY2(!player->playing(), "Close's leading edge ran the jump control");

    open_lookup();
    click(jump);
    QTRY_VERIFY(!surface->isVisible());
    QTRY_VERIFY_WITH_TIMEOUT(player->playing(), 10000);
    player->togglePlayback();
    QTRY_VERIFY(!player->playing());

    // At the narrowest Popup Width every control stays whole, inside the
    // card and clear of the others, and each click reaches its own control.
    settings.popup_width = 100;
    QVERIFY(apply_settings(settings));
    open_lookup();
    QTRY_VERIFY(surface->width() <= 100);
    // The row positions its controls on the next polish.
    QTest::qWait(100);
    const QList<QQuickItem*> all_controls{replay, playback, jump, close};
    for (QQuickItem* control : all_controls) {
        QVERIFY(shown(control));
        const QRectF rect =
            control->mapRectToItem(surface, QRectF(0, 0, control->width(), control->height()));
        QVERIFY2(rect.width() > 0 && rect.left() >= 0 && rect.right() <= surface->width(),
                 qPrintable(control->objectName()));
        for (QQuickItem* other : all_controls) {
            QVERIFY2(other == control || !scene_rect(control).intersects(scene_rect(other)),
                     qPrintable(control->objectName() + QStringLiteral(" overlaps ") +
                                other->objectName()));
        }
    }
    click(playback);
    QTRY_VERIFY_WITH_TIMEOUT(player->playing(), 10000);
    click(playback);
    QTRY_VERIFY(!player->playing());
    click(close);
    QTRY_VERIFY(!surface->isVisible());
    QTest::qWait(300);
    QVERIFY2(!player->playing(), "Close ran another control at the narrowest width");

    open_lookup();
    QTest::qWait(100);
    click(replay);
    QTRY_VERIFY_WITH_TIMEOUT(player->playing(), 10000);
    click(playback);
    QTRY_VERIFY(!player->playing());
    QVERIFY(surface->isVisible());
    click(jump);
    QTRY_VERIFY(!surface->isVisible());
    QTRY_VERIFY_WITH_TIMEOUT(player->playing(), 10000);
}

// SasayakiPlayer.playCue(from:stop:) and seek(seconds:...): the seek's
// completion handler always runs, so a cue played while the player is paused
// exactly at its start still starts, both with a stop at the cue's end
// (Replay) and without (Jump).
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

// PopupLayout keeps the surface inside the reader page at the default window
// and at the minimum one; every shown control stays inside the card.
void ReaderPresentationTest::lookup_popup_fits_the_reader() {
    open_lookup();

    const auto fits = [&] {
        QQuickItem* surface = find("readerLookupSurface");
        QVERIFY(surface != nullptr);
        const QRectF frame =
            surface->mapRectToItem(page_, QRectF(0, 0, surface->width(), surface->height()));
        QVERIFY2(frame.left() >= 0 && frame.top() >= 0 && frame.right() <= page_->width() &&
                     frame.bottom() <= page_->height(),
                 qPrintable(QStringLiteral("surface %1,%2 %3x%4 outside page %5x%6")
                                .arg(frame.left())
                                .arg(frame.top())
                                .arg(frame.width())
                                .arg(frame.height())
                                .arg(page_->width())
                                .arg(page_->height())));
        QList<QQuickItem*> controls;
        collect_shown_controls(surface, controls);
        for (QQuickItem* control : controls) {
            const QRectF rect =
                control->mapRectToItem(surface, QRectF(0, 0, control->width(), control->height()));
            QVERIFY2(rect.left() >= -0.5 && rect.right() <= surface->width() + 0.5,
                     qPrintable(QString::fromLatin1(control->metaObject()->className())));
        }
    };
    fits();

    // A fresh page at the minimum window, as web_view_fills_the_minimum_window
    // does, keeps the popup placement meaningful after the resize.
    object_.reset();
    window_.reset();
    page_ = nullptr;
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(create_page(720, 520));
    open_lookup();
    fits();
}

// nativeTopInfoOverlay: centred title (one line, middle truncation) and the
// top progress line at 12 px with tabular digits; 96 horizontal and 10 top
// padding; text only.
void ReaderPresentationTest::top_info_shows_title_and_progress() {
    QQuickItem* info = find("readerTopInfo");
    QQuickItem* title = find("readerTopTitle");
    QQuickItem* progress = find("readerTopProgress");
    QVERIFY(shown(info));
    QVERIFY(shown(title));
    QVERIFY(shown(progress));
    QCOMPARE(title->property("text").toString(), reader_->title());
    QCOMPARE(title->property("elide").toInt(), 2);  // Text.ElideMiddle
    QCOMPARE(title->property("maximumLineCount").toInt(), 1);
    QCOMPARE(progress->property("text").toString(), reader_->progress_text());
    QVERIFY(!reader_->progress_text().isEmpty());
    const QFont font = progress->property("font").value<QFont>();
    QCOMPARE(font.pixelSize(), 12);
    QCOMPARE(font.featureValue(QFont::Tag("tnum")), 1u);

    const QRectF frame = info->mapRectToItem(page_, QRectF(0, 0, info->width(), info->height()));
    QCOMPARE(frame.top(), 10.0);
    QVERIFY(frame.left() >= 96);
    QVERIFY(frame.right() <= 1100 - 96);
    const QRectF title_frame =
        title->mapRectToItem(page_, QRectF(0, 0, title->width(), title->height()));
    QVERIFY(qAbs(title_frame.center().x() - 550) <= 1);
    QVERIFY(!contains_control(info));

    QVERIFY(!shown(find("readerBottomProgress")));
}

// nativeBottomInfoOverlay: statistics line, then the progress when it is not
// at the top; 11 px tabular digits.
void ReaderPresentationTest::bottom_info_takes_progress_when_not_at_top() {
    auto settings = base_settings();
    settings.show_progress_top = false;
    QVERIFY(apply_settings(settings));
    QTest::qWait(50);

    QVERIFY(!shown(find("readerTopProgress")));
    QQuickItem* progress = find("readerBottomProgress");
    QQuickItem* statistics = find("readerStatisticsLine");
    QVERIFY(shown(progress));
    QVERIFY(shown(statistics));
    QCOMPARE(progress->property("text").toString(), reader_->progress_text());
    QVERIFY(reader_->progress_text().contains(QLatin1Char('\n')));
    QCOMPARE(statistics->property("text").toString(), reader_->statistics_text());
    QVERIFY(!reader_->tracking());
    QVERIFY(!reader_->statistics_text().isEmpty());
    for (QQuickItem* line : {progress, statistics}) {
        const QFont font = line->property("font").value<QFont>();
        QCOMPARE(font.pixelSize(), 11);
        QCOMPARE(font.featureValue(QFont::Tag("tnum")), 1u);
    }
    const QPointF statistics_top = statistics->mapToItem(page_, QPointF());
    const QPointF progress_top = progress->mapToItem(page_, QPointF());
    QVERIFY(statistics_top.y() < progress_top.y());
    QVERIFY(!contains_control(find("readerBottomInfo")));

    settings.show_reading_speed = false;
    settings.show_reading_time = false;
    QVERIFY(apply_settings(settings));
    QTest::qWait(50);
    QVERIFY(!shown(find("readerStatisticsLine")));
}

// nativeBottomControls: the trailing HStack(spacing: 8) of 34 px glass
// buttons with 16 px symbols, inset 32 from the trailing edge and 18 from the
// bottom, in Swift's order.
void ReaderPresentationTest::trailing_buttons_follow_settings() {
    QVERIFY(!shown(find("readerPlaybackButton")));

    const QList<std::pair<const char*, QString>> expected{
        {"readerTrackingButton", QStringLiteral("chart.xyaxis.line")},
        {"readerGoToButton", QStringLiteral("list.bullet")},
        {"readerAppearanceButton", QStringLiteral("paintpalette")},
        {"readerStatisticsButton", QStringLiteral("chart.bar.xaxis")},
        {"readerGalleryButton", QStringLiteral("photo.on.rectangle")},
        {"readerSasayakiButton", QStringLiteral("headphones")},
    };
    const QHash<QString, QString> names{
        {QStringLiteral("readerGoToButton"), QStringLiteral("Go to")},
        {QStringLiteral("readerAppearanceButton"), QStringLiteral("Appearance")},
        {QStringLiteral("readerStatisticsButton"), QStringLiteral("Statistics")},
        {QStringLiteral("readerGalleryButton"), QStringLiteral("Gallery")},
        {QStringLiteral("readerSasayakiButton"), QStringLiteral("Sasayaki")},
    };

    QRectF previous;
    for (const auto& [name, icon] : expected) {
        QQuickItem* button = find(name);
        QVERIFY2(shown(button), name);
        QCOMPARE(button->property("icon").toString(), icon);
        QCOMPARE(button->property("diameter").toInt(), 34);
        QCOMPARE(button->property("iconSize").toReal(), 16.0);
        if (names.contains(QString::fromLatin1(name))) {
            QCOMPARE(button->property("accessibleName").toString(),
                     names.value(QString::fromLatin1(name)));
        }
        const QRectF rect =
            button->mapRectToItem(page_, QRectF(0, 0, button->width(), button->height()));
        QCOMPARE(rect.height(), 34.0);
        QCOMPARE(rect.bottom(), 760.0 - 18);
        if (previous.isValid()) {
            QCOMPARE(rect.left() - previous.right(), 8.0);
        }
        previous = rect;
    }
    QCOMPARE(previous.right(), 1100.0 - 32);

    auto settings = base_settings();
    settings.show_statistics_toggle = false;
    QVERIFY(apply_settings(settings));
    QTest::qWait(50);
    QVERIFY(!shown(find("readerTrackingButton")));
    QVERIFY(shown(find("readerStatisticsButton")));
}

// The statistics toggle shows timer while tracking, else chart.xyaxis.line.
void ReaderPresentationTest::tracking_button_toggles_tracking() {
    QQuickItem* button = find("readerTrackingButton");
    QVERIFY(shown(button));
    QVERIFY(!reader_->tracking());
    click(button);
    QTRY_VERIFY(reader_->tracking());
    QCOMPARE(button->property("icon").toString(), QStringLiteral("timer"));
    click(button);
    QTRY_VERIFY(!reader_->tracking());
    QCOMPARE(button->property("icon").toString(), QStringLiteral("chart.xyaxis.line"));
}

// toggleSidePanel: one active tool; Go to on the leading edge, the others on
// the trailing edge; Go to floats 440 wide and the trailing inspector at
// clamp(0.32 * width, 320, 440), both inside a 12 px inset with
// radius 20 and a 0.7 px border, and the chapter keeps its size. Swift lays
// the panels over nativeBottomControls, so an open trailing panel covers the
// bottom-trailing buttons and closes through its own xmark or Escape.
void ReaderPresentationTest::one_tool_at_a_time() {
    QQuickItem* web = find("readerWeb");
    QVERIFY(web != nullptr);

    QVERIFY(open_tool("readerGoToButton", "goTo"));
    QQuickItem* leading = open_panel("readerLeadingPanel");
    QVERIFY(leading != nullptr);
    QVERIFY(open_panel("readerTrailingPanel") == nullptr);
    QCOMPARE(leading->mapRectToItem(page_, QRectF(0, 0, leading->width(), leading->height())),
             QRectF(12, 12, 440, 760 - 24));
    QCOMPARE(leading->property("radius").toReal(), 20.0);
    auto* border = leading->property("border").value<QObject*>();
    QVERIFY(border != nullptr);
    QCOMPARE(border->property("width").toReal(), 0.7);
    QCOMPARE(web->mapRectToItem(page_, QRectF(0, 0, web->width(), web->height())),
             QRectF(0, 0, 1100, 760));

    // The bottom-trailing buttons lie outside the leading panel.
    QVERIFY(open_tool("readerAppearanceButton", "appearance"));
    QTRY_VERIFY(open_panel("readerLeadingPanel") == nullptr);
    QQuickItem* trailing = open_panel("readerTrailingPanel");
    QVERIFY(trailing != nullptr);
    QCOMPARE(trailing->mapRectToItem(page_, QRectF(0, 0, trailing->width(), trailing->height())),
             QRectF(1100 - 12 - 352, 12, 352, 760 - 24));
    QCOMPARE(web->mapRectToItem(page_, QRectF(0, 0, web->width(), web->height())),
             QRectF(0, 0, 1100, 760));

    click(item_named(trailing, QStringLiteral("inspectorCloseButton")));
    QTRY_COMPARE(page_->property("activeTool").toString(), QString());
    QTRY_VERIFY(open_panel("readerTrailingPanel") == nullptr);

    QVERIFY(open_tool("readerStatisticsButton", "statistics"));
    QTest::keyClick(window_.get(), Qt::Key_Escape);
    QTRY_COMPARE(page_->property("activeTool").toString(), QString());

    // Go to toggles: a second press on its uncovered button closes it.
    QVERIFY(open_tool("readerGoToButton", "goTo"));
    click(find("readerGoToButton"));
    QTRY_COMPARE(page_->property("activeTool").toString(), QString());
}

// The isSidePanelOpen overlay: a click on the page closes the panel and does
// not reach the chapter, so focus mode stays off.
void ReaderPresentationTest::outside_tap_closes_the_panel_only() {
    QVERIFY(open_tool("readerGoToButton", "goTo"));
    click_at(QPointF(800, 380));
    QTRY_COMPARE(page_->property("activeTool").toString(), QString());
    QCOMPARE(page_->property("focusMode").toBool(), false);

    QVERIFY(open_tool("readerAppearanceButton", "appearance"));
    click_at(QPointF(300, 380));
    QTRY_COMPARE(page_->property("activeTool").toString(), QString());
    QCOMPARE(page_->property("focusMode").toBool(), false);
}

// NativeReaderView's isSidePanelOpen overlay takes every button: a right
// click beside an open panel opens no web menu on the chapter, and only a
// left click closes the panel.
void ReaderPresentationTest::right_click_beside_a_panel_stays_off_the_chapter() {
    QQuickItem* web = find("readerWeb");
    QVERIFY(web != nullptr);
    QSignalSpy menus(web, SIGNAL(contextMenuRequested(QWebEngineContextMenuRequest*)));
    QVERIFY(menus.isValid());
    const QPoint beside(800, 380);
    // Without a panel the right click reaches the chapter, so the check
    // below is real.
    QTest::mouseClick(window_.get(), Qt::RightButton, Qt::NoModifier, beside);
    QTRY_COMPARE(menus.count(), 1);
    QTest::keyClick(window_.get(), Qt::Key_Escape);
    menus.clear();

    QVERIFY(open_tool("readerGoToButton", "goTo"));
    QTest::mouseClick(window_.get(), Qt::RightButton, Qt::NoModifier, beside);
    QTest::qWait(300);
    QCOMPARE(menus.count(), 0);
    QCOMPARE(page_->property("activeTool").toString(), QStringLiteral("goTo"));
}

// NativeReaderEscapeDismissal: Escape closes the panel even while the web
// view has focus, and does not close the reader.
void ReaderPresentationTest::escape_closes_the_panel_with_web_focus() {
    QSignalSpy back(page_, SIGNAL(backRequested()));
    QVERIFY(open_tool("readerAppearanceButton", "appearance"));
    QQuickItem* web = find("readerWeb");
    QVERIFY(web != nullptr);
    web->forceActiveFocus();
    QTest::keyClick(window_.get(), Qt::Key_Escape);
    QTRY_COMPARE(page_->property("activeTool").toString(), QString());
    QCOMPARE(back.count(), 0);

    QVERIFY(open_tool("readerGoToButton", "goTo"));
    QTest::keyClick(window_.get(), Qt::Key_Escape);
    QTRY_COMPARE(page_->property("activeTool").toString(), QString());
    QCOMPARE(back.count(), 0);
}

// A closing panel keeps its content while it slides out, and it no longer
// takes input: a click on the covered Appearance button during the exit
// reopens the panel instead of landing on the fading card.
void ReaderPresentationTest::closing_panel_keeps_content_and_passes_clicks() {
    QVERIFY(open_tool("readerAppearanceButton", "appearance"));
    QQuickItem* panel = open_panel("readerTrailingPanel");
    QVERIFY(panel != nullptr);
    QQuickItem* button = find("readerAppearanceButton");
    QVERIFY(button != nullptr);
    const QPointF covered = button->mapToScene(QPointF(button->width() / 2, button->height() / 2));
    QVERIFY(panel->contains(panel->mapFromScene(covered)));

    QPointer<QQuickItem> content = item_named(panel, QStringLiteral("inspectorCloseButton"));
    QVERIFY(content);

    QTest::keyClick(window_.get(), Qt::Key_Escape);
    QTRY_COMPARE(page_->property("activeTool").toString(), QString());
    QVERIFY(shown(panel));
    QCOMPARE(item_named(panel, QStringLiteral("inspectorCloseButton")), content.data());
    QVERIFY(!panel->isEnabled());
    QVERIFY(panel->contains(panel->mapFromScene(covered)));

    // Reopening mid-exit starts from fresh content, as a new Swift sheet does.
    QTest::mouseClick(window_.get(), Qt::LeftButton, Qt::NoModifier, covered.toPoint());
    QTRY_COMPARE(page_->property("activeTool").toString(), QStringLiteral("appearance"));
    QTRY_VERIFY(!content);
    QVERIFY(item_named(panel, QStringLiteral("inspectorCloseButton")) != nullptr);

    // The leading Go to panel follows the same rule through its own loader.
    QTest::keyClick(window_.get(), Qt::Key_Escape);
    QVERIFY(open_tool("readerGoToButton", "goTo"));
    QQuickItem* leading = open_panel("readerLeadingPanel");
    QVERIFY(leading != nullptr);
    QPointer<QQuickItem> goTo = item_named(leading, QStringLiteral("goToTitle"));
    QQuickItem* goToButton = find("readerGoToButton");
    QVERIFY(goToButton != nullptr);
    const QPointF reopen =
        goToButton->mapToScene(QPointF(goToButton->width() / 2, goToButton->height() / 2));
    QTest::keyClick(window_.get(), Qt::Key_Escape);
    QTRY_COMPARE(page_->property("activeTool").toString(), QString());
    QVERIFY(shown(leading));
    QVERIFY(goTo);
    QTest::mouseClick(window_.get(), Qt::LeftButton, Qt::NoModifier, reopen.toPoint());
    QTRY_COMPARE(page_->property("activeTool").toString(), QStringLiteral("goTo"));
    QTRY_VERIFY(!goTo);
}

// An open trailing panel stays against the window edge on every step of a
// window resize instead of gliding after it.
void ReaderPresentationTest::open_panel_follows_resize_without_lag() {
    QVERIFY(open_tool("readerAppearanceButton", "appearance"));
    QQuickItem* panel = open_panel("readerTrailingPanel");
    QVERIFY(panel != nullptr);
    for (int width = 1110; width <= 1200; width += 10) {
        window_->resize(width, 760);
        page_->setSize(QSizeF(width, 760));
        const QRectF rect =
            panel->mapRectToItem(page_, QRectF(0, 0, panel->width(), panel->height()));
        QCOMPARE(rect.right(), qreal(width - 12));
    }
}

// NativeReaderInspectorHeader: leading title, 28 px xmark Close with an 11 px
// symbol, 18 horizontal and 16 top padding.
void ReaderPresentationTest::inspector_header() {
    QVERIFY(open_tool("readerGoToButton", "goTo"));
    QQuickItem* panel = open_panel("readerLeadingPanel");
    QVERIFY(panel != nullptr);
    QQuickItem* title = item_named(panel, QStringLiteral("inspectorTitle"));
    QVERIFY(shown(title));
    QCOMPARE(title->property("text").toString(), QStringLiteral("Go to"));
    const QPointF title_origin = title->mapToItem(panel, QPointF());
    QCOMPARE(title_origin.x(), 18.0);
    QVERIFY(title_origin.y() >= 16);

    QQuickItem* close = item_named(panel, QStringLiteral("inspectorCloseButton"));
    QVERIFY(shown(close));
    QCOMPARE(close->property("icon").toString(), QStringLiteral("xmark"));
    QCOMPARE(close->property("diameter").toInt(), 28);
    QCOMPARE(close->property("iconSize").toReal(), 11.0);
    QCOMPARE(close->property("accessibleName").toString(), QStringLiteral("Close"));
    const QRectF close_frame =
        close->mapRectToItem(panel, QRectF(0, 0, close->width(), close->height()));
    QCOMPARE(close_frame.right(), 440.0 - 18);

    click(close);
    QTRY_COMPARE(page_->property("activeTool").toString(), QString());
}

// ReaderGoToView.bookSummary and NativeReaderInspectorTabBar: cover 46x66,
// two-line title, current position; Search, Chapters and Highlights tabs of
// equal width, Chapters selected first, one selection at a time.
void ReaderPresentationTest::go_to_summary_and_tabs() {
    QVERIFY(open_tool("readerGoToButton", "goTo"));
    QQuickItem* panel = open_panel("readerLeadingPanel");
    QVERIFY(panel != nullptr);

    QQuickItem* cover = item_named(panel, QStringLiteral("goToCover"));
    QVERIFY(shown(cover));
    QCOMPARE(cover->width(), 46.0);
    QCOMPARE(cover->height(), 66.0);
    QQuickItem* title = item_named(panel, QStringLiteral("goToTitle"));
    QVERIFY(shown(title));
    QCOMPARE(title->property("text").toString(), reader_->title());
    QCOMPARE(title->property("maximumLineCount").toInt(), 2);
    QQuickItem* position = item_named(panel, QStringLiteral("goToPosition"));
    QVERIFY(shown(position));
    QCOMPARE(position->property("text").toString(), reader_->position_text());
    QVERIFY(!reader_->position_text().isEmpty());
    QVERIFY(shown(item_named(panel, QStringLiteral("goToJumpButton"))));

    const QList<QQuickItem*> tabs = shown_named(panel, QStringLiteral("inspectorTab"));
    QCOMPARE(tabs.size(), 3);
    const QStringList titles{QStringLiteral("Search"), QStringLiteral("Chapters"),
                             QStringLiteral("Highlights")};
    const QStringList icons{QStringLiteral("magnifyingglass"), QStringLiteral("list.bullet"),
                            QStringLiteral("highlighter")};
    for (int index = 0; index < tabs.size(); ++index) {
        QCOMPARE(tabs[index]->property("text").toString(), titles[index]);
        QCOMPARE(tabs[index]->property("icon").toString(), icons[index]);
        QCOMPARE(tabs[index]->property("selected").toBool(), index == 1);
        QCOMPARE(tabs[index]->width(), tabs[0]->width());
    }

    QVERIFY(QMetaObject::invokeMethod(tabs[0], "clicked"));
    QTRY_VERIFY(tabs[0]->property("selected").toBool());
    QVERIFY(!tabs[1]->property("selected").toBool());
    QVERIFY(!tabs[2]->property("selected").toBool());
    QTRY_VERIFY(shown(item_named(panel, QStringLiteral("goToSearchField"))));

    QVERIFY(QMetaObject::invokeMethod(tabs[2], "clicked"));
    QTRY_VERIFY(tabs[2]->property("selected").toBool());
    QVERIFY(shown_texts(panel).contains(QStringLiteral("No Highlights")));
}

// chaptersTab: the current chapter row is selected; choosing a chapter jumps
// and closes the inspector.
void ReaderPresentationTest::go_to_chapter_row_jumps_and_closes() {
    QVERIFY(open_tool("readerGoToButton", "goTo"));
    QQuickItem* panel = open_panel("readerLeadingPanel");
    QVERIFY(panel != nullptr);
    QList<QQuickItem*> rows;
    QTRY_COMPARE((rows = shown_named(panel, QStringLiteral("goToChapterRow"))).size(),
                 qsizetype(2));
    std::sort(rows.begin(), rows.end(), [](QQuickItem* a, QQuickItem* b) {
        return a->mapToScene(QPointF()).y() < b->mapToScene(QPointF()).y();
    });
    QVERIFY(rows[0]->property("selected").toBool());
    QVERIFY(!rows[1]->property("selected").toBool());

    QVERIFY(QMetaObject::invokeMethod(rows[1], "clicked"));
    QTRY_COMPARE(page_->property("activeTool").toString(), QString());
    if (reader_->restoring()) {
        complete_restore(*reader_);
    }
    QCOMPARE(reader_->chapter_index(), 1);
}

// searchTab and searchResultsContent: the prompt before a query, No matches
// for a query without hits, then results; choosing a result jumps to its
// character (the second spine starts at 10) and closes the inspector.
void ReaderPresentationTest::go_to_search_result_jumps_and_closes() {
    QVERIFY(open_tool("readerGoToButton", "goTo"));
    QQuickItem* panel = open_panel("readerLeadingPanel");
    QVERIFY(panel != nullptr);
    const QList<QQuickItem*> tabs = shown_named(panel, QStringLiteral("inspectorTab"));
    QCOMPARE(tabs.size(), 3);
    QVERIFY(QMetaObject::invokeMethod(tabs[0], "clicked"));

    QQuickItem* field = nullptr;
    QTRY_VERIFY(shown(field = item_named(panel, QStringLiteral("goToSearchField"))));
    QTRY_VERIFY(shown_texts(panel).contains(QStringLiteral("Enter text to search this book")));

    const int chapter = reader_->chapter_index();
    {
        QSignalSpy searched(reader_, &ReaderViewModel::searchChanged);
        field->setProperty("text", QStringLiteral("not-in-this-book"));
        QVERIFY(QMetaObject::invokeMethod(field, "accepted"));
        QTRY_VERIFY(searched.count() >= 2 && reader_->search_state() == 2);
    }
    QTRY_VERIFY(shown_texts(panel).contains(QStringLiteral("No matches")));
    QVERIFY(shown_named(panel, QStringLiteral("goToSearchRow")).isEmpty());
    QCOMPARE(reader_->chapter_index(), chapter);
    QCOMPARE(page_->property("activeTool").toString(), QStringLiteral("goTo"));

    const auto scene_y = [](const QQuickItem* item) { return item->mapToScene(QPointF()).y(); };
    const auto by_y = [&](QList<QQuickItem*> items) {
        std::ranges::sort(items, {}, scene_y);
        return items;
    };

    // groupedSearchResults: one header per chapter with hits, naming it and
    // its count, above that chapter's results.
    {
        QSignalSpy searched(reader_, &ReaderViewModel::searchChanged);
        field->setProperty("text", QStringLiteral("あ"));
        QVERIFY(QMetaObject::invokeMethod(field, "accepted"));
        QTRY_VERIFY(searched.count() >= 2 && reader_->search_state() == 2);
    }
    QList<QQuickItem*> headers;
    QTRY_VERIFY((headers = shown_named(panel, QStringLiteral("goToSearchSection"))).size() == 2);
    headers = by_y(headers);
    QCOMPARE(shown_texts(headers[0]),
             QStringList({QStringLiteral("First Chapter"), QStringLiteral("1 result")}));
    QCOMPARE(shown_texts(headers[1]),
             QStringList({QStringLiteral("Second Chapter"), QStringLiteral("1 result")}));
    const QList<QQuickItem*> hit_rows = by_y(shown_named(panel, QStringLiteral("goToSearchRow")));
    QCOMPARE(hit_rows.size(), qsizetype(2));
    QVERIFY(scene_y(headers[0]) < scene_y(hit_rows[0]));
    QVERIFY(scene_y(hit_rows[0]) < scene_y(headers[1]));
    QVERIFY(scene_y(headers[1]) < scene_y(hit_rows[1]));

    {
        QSignalSpy searched(reader_, &ReaderViewModel::searchChanged);
        field->setProperty("text", QStringLiteral("しす"));
        QVERIFY(QMetaObject::invokeMethod(field, "accepted"));
        QTRY_VERIFY(searched.count() >= 2 && reader_->search_state() == 2);
    }
    QList<QQuickItem*> rows;
    QTRY_VERIFY((rows = shown_named(panel, QStringLiteral("goToSearchRow"))).size() == 2);
    rows = by_y(rows);
    const QList<QQuickItem*> sections = shown_named(panel, QStringLiteral("goToSearchSection"));
    QCOMPARE(sections.size(), qsizetype(1));
    QCOMPARE(shown_texts(sections.first()),
             QStringList({QStringLiteral("Second Chapter"), QStringLiteral("2 results")}));
    QVERIFY(scene_y(sections.first()) < scene_y(rows.first()));
    QVERIFY(QMetaObject::invokeMethod(rows.first(), "clicked"));
    QTRY_COMPARE(page_->property("activeTool").toString(), QString());
    if (reader_->restoring()) {
        complete_restore(*reader_);
    }
    QCOMPARE(reader_->chapter_index(), 1);
    QCOMPARE(reader_->character_offset(), 11);
}

// The Jump to alert: Cancel changes nothing, an invalid count shows Invalid
// input and keeps the inspector, a valid count jumps and closes it.
void ReaderPresentationTest::go_to_jump_dialog() {
    QVERIFY(open_tool("readerGoToButton", "goTo"));
    QQuickItem* panel = open_panel("readerLeadingPanel");
    QVERIFY(panel != nullptr);
    QQuickItem* jump = item_named(panel, QStringLiteral("goToJumpButton"));
    QVERIFY(shown(jump));

    QObject* dialog = find_object("goToJumpDialog");
    QObject* invalid = find_object("goToInvalidDialog");
    QVERIFY(dialog != nullptr);
    QVERIFY(invalid != nullptr);
    QObject* field = dialog->findChild<QObject*>(QStringLiteral("goToJumpField"));
    QVERIFY(field != nullptr);

    click(jump);
    QTRY_VERIFY(dialog->property("opened").toBool());
    field->setProperty("text", QStringLiteral("12"));
    QVERIFY(QMetaObject::invokeMethod(dialog, "reject"));
    QTRY_VERIFY(!dialog->property("visible").toBool());
    QCOMPARE(page_->property("activeTool").toString(), QStringLiteral("goTo"));
    QCOMPARE(reader_->chapter_index(), 0);

    click(jump);
    QTRY_VERIFY(dialog->property("opened").toBool());
    QCOMPARE(field->property("text").toString(), QString());
    field->setProperty("text", QStringLiteral("abc"));
    QVERIFY(QMetaObject::invokeMethod(dialog, "accept"));
    QTRY_VERIFY(invalid->property("visible").toBool());
    QCOMPARE(page_->property("activeTool").toString(), QStringLiteral("goTo"));
    QCOMPARE(reader_->chapter_index(), 0);
    QVERIFY(QMetaObject::invokeMethod(invalid, "close"));
    QTRY_VERIFY(!invalid->property("visible").toBool());

    click(jump);
    QTRY_VERIFY(dialog->property("opened").toBool());
    field->setProperty("text", QStringLiteral("12"));
    QVERIFY(QMetaObject::invokeMethod(dialog, "accept"));
    QTRY_COMPARE(page_->property("activeTool").toString(), QString());
    if (reader_->restoring()) {
        complete_restore(*reader_);
    }
    QCOMPARE(reader_->chapter_index(), 1);
    QCOMPARE(reader_->character_offset(), 12);
}

// NativeReaderView.body `.appearance` branch: NativeReaderInspectorHeader
// ("Appearance", Close) above NativeSettingsDetailView(.appearance), which is
// AppearanceView.nativeAppearanceContent: the same Theme, Text, Layout,
// Display and Popup cards as the Settings page, scrolling inside the panel.
void ReaderPresentationTest::appearance_panel_hosts_the_settings_form() {
    QVERIFY(open_tool("readerAppearanceButton", "appearance"));
    QQuickItem* panel = open_panel("readerTrailingPanel");
    QVERIFY(panel != nullptr);
    QQuickItem* title = item_named(panel, QStringLiteral("inspectorTitle"));
    QVERIFY(shown(title));
    QCOMPARE(title->property("text").toString(), QStringLiteral("Appearance"));
    QVERIFY(shown(item_named(panel, QStringLiteral("inspectorCloseButton"))));

    QQuickItem* form = item_named(panel, QStringLiteral("settings-appearance"));
    QVERIFY2(shown(form), "the Appearance panel does not host the settings form");

    const QStringList texts = shown_texts(panel);
    const QStringList cards{QStringLiteral("Theme"), QStringLiteral("Text"),
                            QStringLiteral("Layout"), QStringLiteral("Display"),
                            QStringLiteral("Popup")};
    for (const QString& card : cards) {
        QVERIFY2(texts.contains(card), qPrintable(card + QStringLiteral(" card title missing")));
    }
    const QStringList rows{
        QStringLiteral("Text Orientation"),   QStringLiteral("Font Size"),
        QStringLiteral("Furigana"),           QStringLiteral("Mode"),
        QStringLiteral("Horizontal Padding"), QStringLiteral("Vertical Padding")};
    for (const QString& row : rows) {
        QVERIFY2(texts.contains(row), qPrintable(row + QStringLiteral(" row missing")));
    }

    const QStringList themeSegments{QStringLiteral("System"), QStringLiteral("Light"),
                                    QStringLiteral("Dark"), QStringLiteral("Sepia"),
                                    QStringLiteral("Custom")};
    for (const QString& segment : themeSegments) {
        QVERIFY2(shown_segment(panel, segment),
                 qPrintable(segment + QStringLiteral(" theme segment missing")));
    }
    const QStringList furiganaSegments{QStringLiteral("Show"), QStringLiteral("Dimmed"),
                                       QStringLiteral("Tap to Reveal"), QStringLiteral("Hidden")};
    for (const QString& segment : furiganaSegments) {
        QVERIFY2(shown_segment(panel, segment),
                 qPrintable(segment + QStringLiteral(" furigana segment missing")));
    }

    // ScrollView clips vertically, so only horizontal clipping fails.
    QList<QQuickItem*> controls;
    collect_shown_controls(form, controls);
    QVERIFY(!controls.isEmpty());
    for (QQuickItem* control : controls) {
        const QRectF rect =
            control->mapRectToItem(panel, QRectF(0, 0, control->width(), control->height()));
        QVERIFY2(rect.left() >= -0.5 && rect.right() <= panel->width() + 0.5,
                 qPrintable(QString::fromLatin1(control->metaObject()->className())));
    }

    QQuickItem* horizontal = shown_segment(panel, "Horizontal");
    QVERIFY(horizontal != nullptr);
    click(horizontal);
    QTRY_COMPARE(reader_->vertical_writing(), false);
    QTRY_COMPARE(
        niratan::settings::SettingsStore::create()->active_reader().settings.vertical_writing,
        false);

    saved_.reset();
    QVERIFY(apply_settings(base_settings()));
}

void ReaderPresentationTest::side_panel_contains_wheel_input_data() {
    QTest::addColumn<bool>("touchpad");
    QTest::newRow("mouse") << false;
    QTest::newRow("touchpad") << true;
}

void ReaderPresentationTest::side_panel_contains_wheel_input() {
    QFETCH(bool, touchpad);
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
    window->resize(800, 550);
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window));
    QVERIFY(reader_->openBook(folder_));
    QTRY_VERIFY(!reader_->restoring());

    // The restore message can precede the first painted frame of the
    // revealed chapter. Send input only after a frame with its wheel handler.
    auto* web = item_named(window->contentItem(), QStringLiteral("readerWeb"));
    QVERIFY(web != nullptr);
    QQmlEngine::setObjectOwnership(&js_receiver_, QQmlEngine::CppOwnership);
    engine.globalObject().setProperty(QStringLiteral("hoshiTestReceiver"),
                                      engine.newQObject(&js_receiver_));
    const auto wheel_ready = [&] {
        return run_reader_javascript(web,
                                     QStringLiteral(R"JS(
            (() => {
                if (window.hoshiReaderRestoreToken !== '%1' ||
                    !window.hoshiWheelNavigationRegistered || !window.hoshiWheelNavigationEnabled ||
                    getComputedStyle(document.documentElement).opacity !== '1') return false;
                if (window.testWheelReady === undefined) {
                    window.testWheelReady = false;
                    requestAnimationFrame(() => requestAnimationFrame(() => {
                        window.testWheelReady = true;
                    }));
                }
                return window.testWheelReady;
            })()
        )JS")
                                         .arg(revision(*reader_)))
            .toBool();
    };
    QTRY_VERIFY(wheel_ready());

    const QPointF over_book(100, window->height() / 2);
    static const QPointingDevice trackpad(
        QStringLiteral("test touchpad"), 9002, QInputDevice::DeviceType::TouchPad,
        QPointingDevice::PointerType::Finger, QInputDevice::Capability::Position, 1, 0);
    const auto* device = touchpad ? &trackpad : QPointingDevice::primaryPointingDevice();
    ulong stamp = 100000;
    const auto wheel = [&](const QPointF& pos, int delta) {
        QWheelEvent event(pos, window->mapToGlobal(pos), touchpad ? QPoint(0, delta) : QPoint(),
                          QPoint(0, delta), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false,
                          Qt::MouseEventNotSynthesized, device);
        event.setTimestamp(stamp += 120);
        QCoreApplication::sendEvent(window, &event);
    };

    // With no panel the wheel turns the page, so the checks below are not
    // passing only because wheel input never reaches the chapter.
    QSignalSpy turns(reader_, &ReaderViewModel::pageTurnRequested);
    wheel(over_book, -120);
    QTRY_COMPARE(turns.count(), 1);
    QTest::qWait(200);
    turns.clear();

    auto* button = item_named(window->contentItem(), QStringLiteral("readerAppearanceButton"));
    QVERIFY(shown(button));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                      button->mapToScene(button->boundingRect().center()).toPoint());
    auto* panel = item_named(window->contentItem(), QStringLiteral("readerTrailingPanel"));
    QVERIFY(panel != nullptr);
    auto* form = item_named(panel, QStringLiteral("settings-appearance"));
    QVERIFY(form != nullptr);
    auto* flick = form->property("flickable").value<QQuickItem*>();
    QVERIFY(flick != nullptr);
    QTRY_VERIFY(panel->opacity() == 1);
    QTRY_VERIFY(flick->property("contentHeight").toReal() > flick->height());
    const QPointF over_form = flick->mapToScene(QPointF(flick->width() / 2, flick->height() / 2));

    // NativeReaderView's isSidePanelOpen overlay covers the page, so a wheel
    // over the chapter while a panel is open never turns it.
    wheel(over_book, -120);
    QTest::qWait(220);
    QCOMPARE(turns.count(), 0);

    wheel(over_form, -120);
    QTRY_VERIFY(flick->property("contentY").toReal() > 0);
    // Exercise both boundaries without depending on how many rows the form has.
    for (const bool bottom : {false, true}) {
        const qreal end = flick->property("contentHeight").toReal() - flick->height();
        flick->setProperty("contentY", bottom ? end : 0.0);
        QTRY_VERIFY(flick->property(bottom ? "atYEnd" : "atYBeginning").toBool());
        wheel(over_form, bottom ? -120 : 120);
        QTest::qWait(220);
        QCOMPARE(turns.count(), 0);
    }

    // The Gallery covers the chapter too: a wheel over its header band,
    // outside its list, never turns the page behind it.
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(panel->opacity() == 0);
    auto* gallery_button = item_named(window->contentItem(), QStringLiteral("readerGalleryButton"));
    QVERIFY(shown(gallery_button));
    QTest::mouseClick(
        window, Qt::LeftButton, Qt::NoModifier,
        gallery_button->mapToScene(gallery_button->boundingRect().center()).toPoint());
    auto* gallery = item_named(window->contentItem(), QStringLiteral("readerGallery"));
    QTRY_VERIFY(shown(gallery));
    wheel(gallery->mapToScene(QPointF(gallery->width() / 2, 20)), -120);
    QTest::qWait(220);
    QCOMPARE(turns.count(), 0);

    // An open lookup card keeps the wheel over its border and action bar;
    // only the results inside it scroll.
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!shown(gallery));
    send(*reader_, QStringLiteral("textSelected"),
         QJsonObject{{"token", revision(*reader_)},
                     {"text", kWord},
                     {"sentence", kWord},
                     {"rect", QJsonObject{{"x", 100}, {"y", 100}, {"width", 30}, {"height", 30}}},
                     {"normalizedOffset", 0}});
    auto* surface = item_named(window->contentItem(), QStringLiteral("readerLookupSurface"));
    QVERIFY(surface != nullptr);
    QTRY_VERIFY(surface->isVisible());
    wheel(surface->mapToScene(QPointF(surface->width() / 2, 3)), -120);
    QTest::qWait(220);
    QCOMPARE(turns.count(), 0);
}

// A click on a tool button keeps the keyboard where it was, so a chapter that
// held focus would still take the arrow keys under an open panel and scroll
// itself. Opening a panel takes the keyboard from the chapter to the page,
// whose key handling turns no page while a panel is open.
void ReaderPresentationTest::side_panel_takes_keys_from_the_chapter() {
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
    window->resize(800, 550);
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window));
    QVERIFY(reader_->openBook(folder_));
    QTRY_VERIFY(!reader_->restoring());

    auto* web = item_named(window->contentItem(), QStringLiteral("readerWeb"));
    QVERIFY(web != nullptr);
    const auto chapter_has_focus = [&] {
        for (auto* item = window->activeFocusItem(); item; item = item->parentItem()) {
            if (item == web)
                return true;
        }
        return false;
    };
    web->forceActiveFocus();
    QTRY_VERIFY(chapter_has_focus());

    auto* button = item_named(window->contentItem(), QStringLiteral("readerAppearanceButton"));
    QVERIFY(shown(button));
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                      button->mapToScene(button->boundingRect().center()).toPoint());
    auto* panel = item_named(window->contentItem(), QStringLiteral("readerTrailingPanel"));
    QVERIFY(panel != nullptr);
    QTRY_VERIFY(panel->opacity() == 1);
    QVERIFY(!chapter_has_focus());

    QSignalSpy turns(reader_, &ReaderViewModel::pageTurnRequested);
    QTest::keyClick(window, Qt::Key_Right);
    QTest::keyClick(window, Qt::Key_Space);
    QTest::qWait(200);
    QCOMPARE(turns.count(), 0);
    QVERIFY(!chapter_has_focus());

    // Escape still closes the panel from there.
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!panel->isVisible());
}

// NativeReaderSidePanel is an opaque overlay above the bottom controls, so the
// tool buttons it covers take no hover and no click through it.
void ReaderPresentationTest::side_panel_covers_the_tool_buttons() {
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
    window->resize(800, 550);
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window));
    QVERIFY(reader_->openBook(folder_));
    QTRY_VERIFY(!reader_->restoring());

    auto* button = item_named(window->contentItem(), QStringLiteral("readerAppearanceButton"));
    QVERIFY(shown(button));
    const QPoint over_button = button->mapToScene(button->boundingRect().center()).toPoint();
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, over_button);
    auto* panel = item_named(window->contentItem(), QStringLiteral("readerTrailingPanel"));
    QVERIFY(panel != nullptr);
    QTRY_VERIFY(panel->opacity() == 1);
    QVERIFY(panel->contains(panel->mapFromScene(over_button)));

    // The panel opens over the button the pointer just clicked: moving inside
    // the panel leaves the button, so its tooltip does not stay over the panel.
    for (int x = over_button.x(); x >= over_button.x() - 60; x -= 4)
        QTest::mouseMove(window, QPoint(x, over_button.y()));
    QTRY_VERIFY(!button->property("hovered").toBool());

    // The pointer leaves for the chapter, then comes back across the panel to
    // the covered button in many small moves, as a real pointer does.
    for (int x = over_button.x(); x >= 100; x -= 8)
        QTest::mouseMove(window, QPoint(x, over_button.y()));
    QTRY_VERIFY(!button->property("hovered").toBool());
    for (int x = 100; x <= over_button.x(); x += 8)
        QTest::mouseMove(window, QPoint(x, over_button.y()));
    QTest::mouseMove(window, over_button);
    QTest::qWait(50);
    QVERIFY(!button->property("hovered").toBool());

    // A click there belongs to the panel, whatever it lands on; the covered
    // button never requests its tool.
    auto* controls = item_named(window->contentItem(), QStringLiteral("readerBottomControls"));
    QVERIFY(controls != nullptr);
    QSignalSpy requests(controls, SIGNAL(toolRequested(QString)));
    // A blank part of the panel, between its header and its form.
    const QPoint blank = panel->mapToScene(QPointF(panel->width() / 2, 4)).toPoint();
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, blank);
    QTest::qWait(100);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, over_button);
    QTest::qWait(100);
    QCOMPARE(requests.count(), 0);
    QVERIFY(panel->isVisible());
}

// AppearanceView's Horizontal/Vertical Padding Steppers reach
// NativeReaderView.injectReader unchanged: PagePaddingCss, columnGap and
// bottomPaddingCss follow the saved values.
void ReaderPresentationTest::stored_padding_reaches_the_reader_document() {
    auto settings = base_settings();
    settings.horizontal_padding = 80;
    settings.vertical_padding = 50;
    settings.vertical_writing = true;
    settings.font_size = 22;
    QVERIFY(apply_settings(settings));
    complete_restore(*reader_);

    const std::string document = reader_->document_for("first.xhtml");
    QVERIFY2(document.find("padding: 25vh 40vw !important;") != std::string::npos,
             document.c_str());
    QVERIFY2(document.find("column-gap: calc(50vh + 22px) !important;") != std::string::npos,
             document.c_str());
    QVERIFY2(document.find("padding-bottom: calc(25vh + 22px) !important;") != std::string::npos,
             document.c_str());
    QVERIFY2(document.find("max-width: 20vw !important;") != std::string::npos, document.c_str());
    QVERIFY2(document.find("max-height: calc(50vh - 11px) !important;") != std::string::npos,
             document.c_str());

    reader_->closeBook();
    QVERIFY(reader_->openBook(folder_));
    complete_restore(*reader_);
    const std::string reopened = reader_->document_for("first.xhtml");
    QVERIFY2(reopened.find("padding: 25vh 40vw !important;") != std::string::npos,
             reopened.c_str());
    QVERIFY2(reopened.find("column-gap: calc(50vh + 22px) !important;") != std::string::npos,
             reopened.c_str());
}

// AppearanceView's Stepper ranges: Horizontal Padding 0...80 and Vertical
// Padding 0...50, clamped at both ends.
void ReaderPresentationTest::padding_setters_use_swift_ranges() {
    const int originalHorizontal = reader_->horizontal_padding();
    const int originalVertical = reader_->vertical_padding();

    reader_->setHorizontalPadding(80);
    QCOMPARE(reader_->horizontal_padding(), 80);
    reader_->setHorizontalPadding(81);
    QCOMPARE(reader_->horizontal_padding(), 80);
    reader_->setHorizontalPadding(-1);
    QCOMPARE(reader_->horizontal_padding(), 0);

    reader_->setVerticalPadding(50);
    QCOMPARE(reader_->vertical_padding(), 50);
    reader_->setVerticalPadding(51);
    QCOMPARE(reader_->vertical_padding(), 50);
    reader_->setVerticalPadding(-1);
    QCOMPARE(reader_->vertical_padding(), 0);

    // Direct edits are transient and do not invalidate the watched file.
    reader_->setHorizontalPadding(originalHorizontal);
    reader_->setVerticalPadding(originalVertical);
}

// updateReaderContentCoverage: the statistics inspector keeps the reader a
// tracking context; other tools and the gallery cover it.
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

// The .gallery overlay covers the whole reader with its header. A thumbnail
// opens GalleryImagePreview, whose Previous and Next are disabled for a single
// image; the first Escape closes the preview only, the second the gallery.
// Browsing never moves the chapter.
void ReaderPresentationTest::gallery_covers_the_reader() {
    const int chapter = reader_->chapter_index();
    QVERIFY(open_tool("readerGalleryButton", "gallery"));
    QQuickItem* gallery = find("readerGallery");
    QVERIFY(shown(gallery));
    QCOMPARE(gallery->mapRectToItem(page_, QRectF(0, 0, gallery->width(), gallery->height())),
             QRectF(0, 0, 1100, 760));
    QVERIFY(!page_->property("statisticsContextActive").toBool());
    QVERIFY(shown_texts(gallery).contains(QStringLiteral("Gallery")));
    QTRY_VERIFY(!reader_->gallery_loading());
    QCOMPARE(reader_->gallery_images().size(), 1);

    QQuickItem* thumbnail = nullptr;
    QTRY_VERIFY(shown(thumbnail = item_named(gallery, QStringLiteral("galleryThumbnail"))));
    click(thumbnail);
    QQuickItem* preview = nullptr;
    QTRY_VERIFY(shown(preview = item_named(page_, QStringLiteral("galleryPreview"))));
    QQuickItem* previous = item_named(preview, QStringLiteral("galleryPrevious"));
    QQuickItem* next = item_named(preview, QStringLiteral("galleryNext"));
    QVERIFY(previous != nullptr);
    QVERIFY(next != nullptr);
    QVERIFY(!previous->isEnabled());
    QVERIFY(!next->isEnabled());
    QCOMPARE(reader_->chapter_index(), chapter);

    QTest::keyClick(window_.get(), Qt::Key_Escape);
    QTRY_VERIFY(!shown(item_named(page_, QStringLiteral("galleryPreview"))));
    QCOMPARE(page_->property("activeTool").toString(), QStringLiteral("gallery"));
    QVERIFY(shown(item_named(gallery, QStringLiteral("galleryThumbnail"))));

    QTest::keyClick(window_.get(), Qt::Key_Escape);
    QTRY_COMPARE(page_->property("activeTool").toString(), QString());
    QTRY_VERIFY(!shown(find("readerGallery")));
    QCOMPARE(reader_->chapter_index(), chapter);
}

// The Gallery covers the reader as a page of its own: a click on its blank
// area never reaches the tool buttons drawn under it. The wheel is checked in
// side_panel_contains_wheel_input, which loads a real chapter.
void ReaderPresentationTest::gallery_keeps_input_from_the_reader() {
    QVERIFY(open_tool("readerGalleryButton", "gallery"));
    QQuickItem* gallery = find("readerGallery");
    QVERIFY(shown(gallery));
    QTRY_VERIFY(!reader_->gallery_loading());
    QQuickItem* appearance = find("readerAppearanceButton");
    QVERIFY(appearance != nullptr && appearance->isVisible());
    click(appearance);
    QTest::qWait(300);
    QCOMPARE(page_->property("activeTool").toString(), QStringLiteral("gallery"));
}

// GalleryView.body with no images: once indexing ends, the else-if
// images.isEmpty branch shows No Images and nothing to preview. Escape closes
// the gallery without moving the chapter. The text-only book is opened for
// this case only; cleanup reopens the image book.
void ReaderPresentationTest::gallery_without_images() {
    object_.reset();
    window_.reset();
    page_ = nullptr;
    const QString source = data_root_.path() + QStringLiteral("/text_only.epub");
    QVERIFY(niratan::test::write_epub(source.toStdString(), "文字だけの本", "あいうえお",
                                      "かきくけこ"));
    reader_->closeBook();
    QVERIFY(reader_->importAndOpen(QUrl::fromLocalFile(source)));
    complete_restore(*reader_);
    QVERIFY(create_page(1100, 760));

    const int chapter = reader_->chapter_index();
    QVERIFY(open_tool("readerGalleryButton", "gallery"));
    QQuickItem* gallery = find("readerGallery");
    QVERIFY(shown(gallery));
    QTRY_VERIFY(!reader_->gallery_loading());
    QCOMPARE(reader_->gallery_images().size(), 0);
    QTRY_VERIFY(shown_texts(gallery).contains(QStringLiteral("No Images")));
    QVERIFY(shown_named(page_, QStringLiteral("galleryThumbnail")).isEmpty());
    QVERIFY(!shown(item_named(page_, QStringLiteral("galleryPreview"))));

    QTest::keyClick(window_.get(), Qt::Key_Escape);
    QTRY_COMPARE(page_->property("activeTool").toString(), QString());
    QCOMPARE(reader_->chapter_index(), chapter);

    QVERIFY(open_tool("readerGoToButton", "goTo"));
    QQuickItem* panel = open_panel("readerLeadingPanel");
    QVERIFY(panel != nullptr);
    QTRY_VERIFY(shown_texts(panel).contains(QStringLiteral("No Chapters")));
    QVERIFY(shown_named(panel, QStringLiteral("goToChapterRow")).isEmpty());
}

// SasayakiSheet without audio: the playback header is absent and the
// automatic tab choice is Resources; choosing Settings shows its content.
void ReaderPresentationTest::sasayaki_button_opens_its_inspector() {
    QVERIFY(open_tool("readerSasayakiButton", "sasayaki"));
    QQuickItem* panel = open_panel("readerTrailingPanel");
    QVERIFY(panel != nullptr);
    QQuickItem* inspector = item_named(panel, QStringLiteral("sasayakiInspector"));
    QVERIFY(shown(inspector));
    QVERIFY(!shown(item_named(panel, QStringLiteral("sasayakiPlaybackHeader"))));

    const QList<QQuickItem*> tabs = shown_named(panel, QStringLiteral("inspectorTab"));
    QStringList titles;
    for (QQuickItem* tab : tabs) {
        titles.append(tab->property("text").toString());
    }
    QCOMPARE(titles,
             (QStringList{QStringLiteral("Resources"), QStringLiteral("Chapters"),
                          QStringLiteral("Settings")}));
    QVERIFY(tabs[0]->property("selected").toBool());
    QVERIFY(!tabs[1]->property("selected").toBool());
    QVERIFY(!tabs[2]->property("selected").toBool());

    QVERIFY(QMetaObject::invokeMethod(tabs[2], "clicked"));
    QTRY_VERIFY(tabs[2]->property("selected").toBool());
    QVERIFY(!tabs[0]->property("selected").toBool());
    QVERIFY(!tabs[1]->property("selected").toBool());
    QTRY_VERIFY(shown(item_named(panel, QStringLiteral("sasayakiSettingsContent"))));
    QCOMPARE(page_->property("activeTool").toString(), QStringLiteral("sasayaki"));
}

// SasayakiSheet.settingsTab: the Delay and Speed sliders write the player on a
// keyboard step and when a drag ends; the setter clamps the value.
void ReaderPresentationTest::sasayaki_settings_sliders_write_the_player() {
    QVERIFY(open_tool("readerSasayakiButton", "sasayaki"));
    QQuickItem* panel = open_panel("readerTrailingPanel");
    QVERIFY(panel != nullptr);
    const QList<QQuickItem*> tabs = shown_named(panel, QStringLiteral("inspectorTab"));
    QCOMPARE(tabs.size(), 3);
    QVERIFY(QMetaObject::invokeMethod(tabs[2], "clicked"));
    QQuickItem* content = nullptr;
    QTRY_VERIFY((content = item_named(panel, QStringLiteral("sasayakiSettingsContent"))) &&
                shown(content));

    QList<QQuickItem*> controls;
    collect_shown_controls(content, controls);
    QList<QQuickItem*> sliders;
    for (QQuickItem* control : controls) {
        if (control->inherits("QQuickSlider")) {
            sliders.append(control);
        }
    }
    std::sort(sliders.begin(), sliders.end(), [](QQuickItem* a, QQuickItem* b) {
        return a->mapToScene(QPointF()).y() < b->mapToScene(QPointF()).y();
    });
    QCOMPARE(sliders.size(), 2);

    sliders[0]->forceActiveFocus();
    QTest::keyClick(window_.get(), Qt::Key_Right);
    QTRY_VERIFY(shown_texts(content).contains(QStringLiteral("+0.05s")));

    const QPoint start =
        sliders[0]
            ->mapToScene(QPointF(sliders[0]->width() / 2, sliders[0]->height() / 2))
            .toPoint();
    const QPoint end =
        sliders[0]->mapToScene(QPointF(sliders[0]->width(), sliders[0]->height() / 2)).toPoint();
    QTest::mousePress(window_.get(), Qt::LeftButton, Qt::NoModifier, start);
    constexpr int kSteps = 12;
    for (int step = 1; step <= kSteps; ++step) {
        QTest::mouseMove(window_.get(), start + (end - start) * step / kSteps, 10);
    }
    QTest::mouseRelease(window_.get(), Qt::LeftButton, Qt::NoModifier, end);
    QTRY_VERIFY(shown_texts(content).contains(QStringLiteral("+2.00s")));

    sliders[1]->forceActiveFocus();
    QTest::keyClick(window_.get(), Qt::Key_Right);
    QTRY_VERIFY(shown_texts(content).contains(QStringLiteral("1.05x")));
}

// nativeTopInfoOverlay without the title keeps the progress line; with no
// title and no progress there is no overlay.
void ReaderPresentationTest::top_info_hides_disabled_lines() {
    auto settings = base_settings();
    settings.show_title = false;
    settings.show_progress_top = true;
    QVERIFY(apply_settings(settings));
    QTest::qWait(50);
    QVERIFY(!shown(find("readerTopTitle")));
    QVERIFY(shown(find("readerTopProgress")));
    QCOMPARE(find("readerTopProgress")->property("text").toString(), reader_->progress_text());

    settings.show_progress = false;
    settings.show_chapter_progress = false;
    QVERIFY(apply_settings(settings));
    QTest::qWait(50);
    QVERIFY(reader_->progress_text().isEmpty());
    QVERIFY(!shown(find("readerTopInfo")));
}

// highlightsTab: a highlight row shows its trimmed text; choosing it jumps
// and closes the inspector; its Delete context action removes it and keeps
// the inspector open.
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
    QVERIFY(QMetaObject::invokeMethod(rows.first(), "clicked"));
    QTRY_COMPARE(page_->property("activeTool").toString(), QString());
    if (reader_->restoring()) {
        complete_restore(*reader_);
    }
    QCOMPARE(reader_->chapter_index(), 1);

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

// nativeBottomControls' playback toggle: shown with enable, show and loaded
// audio; waveform while stopped and pause.fill while playing. The Sasayaki
// inspector shows its playback header with audio, and switching its tabs
// leaves playback alone. Hiding the toggle keeps the Sasayaki entry.
void ReaderPresentationTest::playback_toggle_follows_audio() {
    SasayakiViewModel* player = nullptr;
    for (auto* candidate : page_->findChildren<SasayakiViewModel*>()) {
        player = candidate;
    }
    QVERIFY(player != nullptr);
    const QString audio = data_root_.path() + QStringLiteral("/silence.wav");
    QVERIFY(write_silent_wav(audio, 60));
    QVERIFY(player->openAudio(QUrl::fromLocalFile(audio)));
    QTRY_VERIFY(player->has_audio());
    QVERIFY(!player->playing());

    QQuickItem* button = nullptr;
    QTRY_VERIFY(shown(button = find("readerPlaybackButton")));
    QCOMPARE(button->property("icon").toString(), QStringLiteral("waveform"));
    click(button);
    QTRY_VERIFY_WITH_TIMEOUT(player->playing(), 10000);
    QTRY_COMPARE(button->property("icon").toString(), QStringLiteral("pause.fill"));

    QVERIFY(open_tool("readerSasayakiButton", "sasayaki"));
    QQuickItem* panel = open_panel("readerTrailingPanel");
    QVERIFY(panel != nullptr);
    QVERIFY(shown(item_named(panel, QStringLiteral("sasayakiPlaybackHeader"))));
    const QList<QQuickItem*> tabs = shown_named(panel, QStringLiteral("inspectorTab"));
    QCOMPARE(tabs.size(), 3);
    for (QQuickItem* tab : tabs) {
        QVERIFY(QMetaObject::invokeMethod(tab, "clicked"));
        QTRY_VERIFY(tab->property("selected").toBool());
        QVERIFY(player->playing());
    }
    QTest::keyClick(window_.get(), Qt::Key_Escape);
    QTRY_COMPARE(page_->property("activeTool").toString(), QString());

    click(button);
    QTRY_VERIFY(!player->playing());
    QTRY_COMPARE(button->property("icon").toString(), QStringLiteral("waveform"));

    auto settings = base_settings();
    settings.show_sasayaki_toggle = false;
    QVERIFY(apply_settings(settings));
    QTest::qWait(50);
    QVERIFY(player->has_audio());
    QVERIFY(!shown(find("readerPlaybackButton")));
    QVERIFY(shown(find("readerSasayakiButton")));
}

// Statistics and Sasayaki controls disappear with their features.
void ReaderPresentationTest::disabled_tools_are_hidden() {
    object_.reset();
    window_.reset();
    page_ = nullptr;
    QVERIFY(write_global_settings(false, false));
    reader_->closeBook();
    QVERIFY(reader_->openBook(folder_));
    complete_restore(*reader_);
    QVERIFY(create_page(1100, 760));

    QVERIFY(!shown(find("readerTrackingButton")));
    QVERIFY(!shown(find("readerStatisticsButton")));
    QVERIFY(!shown(find("readerSasayakiButton")));
    QVERIFY(!shown(find("readerPlaybackButton")));
    QVERIFY(!shown(find("readerStatisticsLine")));
    QVERIFY(shown(find("readerGoToButton")));
    QVERIFY(shown(find("readerAppearanceButton")));
    QVERIFY(shown(find("readerGalleryButton")));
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
    QVERIFY(reader_->importAndOpen(QUrl::fromLocalFile(QString::fromStdString(source.string()))));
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
        QTest::qWait(300);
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
    QCOMPARE(reader_->chapter_progress(),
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
    QVERIFY(reader_->importAndOpen(QUrl::fromLocalFile(QString::fromStdString(source.string()))));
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
            QTest::qWait(180);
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
        !reader_->importAndOpen(QUrl::fromLocalFile(QString::fromStdString(source.string())))) {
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

// NativeReaderView.injectReader's host fallback (asyncAfter 3 s): a chapter
// whose injected script never runs, here swallowed by an unclosed template,
// is shown anyway and its restore ends.
void ReaderPresentationTest::an_unscripted_chapter_is_revealed_by_the_host() {
    const auto source = niratan::storage::data_root() / "unscripted.epub";
    QVERIFY(niratan::test::write_epub(source, "Unscripted", "本文</p><template><p>", "本文"));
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
    QTRY_VERIFY_WITH_TIMEOUT(!reader_->restoring(), 8000);
    QCOMPARE(run_reader_javascript(
                 web, QStringLiteral("getComputedStyle(document.documentElement).opacity"))
                 .toString(),
             QStringLiteral("1"));
}

// NativeReaderModel.handleRestoreCompleted runs for restoreFallback too: a
// restore that stalls past 2500 ms still reaches documentRestored once.
void ReaderPresentationTest::a_stalled_restore_still_completes() {
    const auto source = niratan::storage::data_root() / "stalled.epub";
    QVERIFY(niratan::test::write_epub(
        source, "Stalled",
        "本文</p><script>Object.defineProperty(document.fonts, 'ready', { value: new "
        "Promise(() => {}) });</script><p>",
        "本文"));
    auto* profile = QWebEngineProfile::defaultProfile();
    niratan::ui::ReaderSchemeHandler handler;
    handler.set_view_model(reader_);
    profile->installUrlSchemeHandler(QByteArrayLiteral("reader"), &handler);
    const auto remove_handler = qScopeGuard([&] { profile->removeUrlSchemeHandler(&handler); });

    QSignalSpy restored(reader_, &ReaderViewModel::documentRestored);
    QQmlApplicationEngine engine;
    QQuickWindow* window = open_reader_window(engine, source);
    QVERIFY(window != nullptr);
    auto* web = item_named(window->contentItem(), QStringLiteral("readerWeb"));
    QVERIFY(web != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(!reader_->restoring(), 6000);
    QCOMPARE(restored.count(), 1);
    QCOMPARE(run_reader_javascript(
                 web, QStringLiteral("getComputedStyle(document.documentElement).opacity"))
                 .toString(),
             QStringLiteral("1"));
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
    QTest::qWait(1000);

    QCOMPARE(run_reader_javascript(web, QStringLiteral("location.pathname")).toString(),
             QStringLiteral("/second.xhtml"));
    QCOMPARE(reader_->chapter_index(), 1);
}

// jumpToLink wiring through the WebKit coordinator's link policy: anchors in
// the rendered document are clicked, so interception, lookup dismissal and the
// browser-side jump all run. A same-spine destination below the first viewport
// stores the DOM progress it reached; a missing fragment restores zero; a
// present-empty fragment is observed at the reader's jumpToFragment call.
// Cross-spine present-empty and missing fragments keep their initial restore
// expressions.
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
    QVERIFY(reader_->importAndOpen(QUrl::fromLocalFile(source)));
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
        QTest::qWait(50);
    };

    // The anchors sit at the chapter start; a jump leaves them off-screen.
    const auto scroll_to_start = [&run_js] {
        const QVariant value = run_js(QStringLiteral(
            "window.hoshiReader.setScrollOffset(window.hoshiReader.getScrollContext(), 0); 1"));
        QVERIFY(value.isValid());
        QTest::qWait(50);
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

// The visible lookup cards. There is at most one per root lookup (an owner
// decision): a selection inside it is looked up in place.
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
    for (QQuickItem* child : surface->childItems()) {
        if (child->inherits("QQuickWebEngineView")) {
            return child;
        }
    }
    return nullptr;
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

// A dictionary-link redirect inside the popup: the page asks the model for the
// entries and renders them, as a glossary link does.
void ReaderPresentationTest::make_popup_history(QQuickItem* surface) {
    QQuickItem* web = popup_web(surface);
    QVERIFY(web != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(popup_js(web,
                                      QStringLiteral("typeof window.webkit?.messageHandlers"
                                                     "?.lookupRedirect")) ==
                                 QStringLiteral("object"),
                             10000);
    popup_js(web,
             QStringLiteral("window.hoshiRedirected = 'waiting';"
                            "window.webkit.messageHandlers.lookupRedirect.postMessage('生徒')"
                            ".then(count => { if (count > 0) redirect(count);"
                            " window.hoshiRedirected = String(count); }); 1"));
    QTRY_COMPARE_WITH_TIMEOUT(popup_js(web, QStringLiteral("window.hoshiRedirected")).toString(),
                              QStringLiteral("1"), 10000);
}

namespace {

QObject* popup_model_of(QQuickItem* surface) {
    return surface->property("popupModel").value<QObject*>();
}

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

// Owner decision, departing from PopupPresentationCoordinator.present: a
// selection inside the card (PopupWebView.Coordinator.didReceive textSelected)
// looks the text up in the same card, which keeps its place, size and
// controls, and records one back step.
void ReaderPresentationTest::a_word_in_a_popup_looks_it_up_in_place() {
    auto settings = base_settings();
    settings.popup_action_bar = true;
    QVERIFY(apply_settings(settings));
    open_lookup();
    QTRY_COMPARE(popup_stack().size(), qsizetype(1));
    QQuickItem* card = popup_stack().first();
    QObject* model = popup_model_of(card);
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), kWord, 10000);
    const QRectF frame = scene_rect_of(card);
    const QRectF anchor = card->property("selectionAnchor").toRectF();
    const QString document = model->property("html").toString();

    QVERIFY2(click_popup_word(card, QStringLiteral("生徒")),
             "the popup document never showed the glossary word");
    QTRY_COMPARE_WITH_TIMEOUT(model->property("backCount").toInt(), 1, 10000);
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), QStringLiteral("生徒"), 10000);
    QCOMPARE(popup_stack().size(), qsizetype(1));
    QCOMPARE(popup_stack().first(), card);
    QCOMPARE(model->property("forwardCount").toInt(), 0);
    QCOMPARE(model->property("html").toString(), document);
    QCOMPARE(scene_rect_of(card), frame);
    QCOMPARE(card->property("selectionAnchor").toRectF(), anchor);
    QCOMPARE(items_named(page_, QStringLiteral("lookupCloseButton")).size(), qsizetype(1));
    QVERIFY(shown(item_named(card, QStringLiteral("lookupCloseButton"))));
    QVERIFY(shown(item_named(card, QStringLiteral("lookupBackButton"))));
}

// A selection while forward steps exist drops them, as popup.js redirect
// does; a selection without entries changes nothing.
void ReaderPresentationTest::a_selection_at_a_middle_step_drops_the_forward_steps() {
    open_lookup();
    QTRY_COMPARE(popup_stack().size(), qsizetype(1));
    QQuickItem* card = popup_stack().first();
    QObject* model = popup_model_of(card);
    QVERIFY(click_popup_word(card, QStringLiteral("生徒")));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), QStringLiteral("生徒"), 10000);
    QVERIFY(QMetaObject::invokeMethod(model, "navigateBack"));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), kWord, 10000);
    QCOMPARE(model->property("forwardCount").toInt(), 1);

    QVERIFY(click_popup_word(card, QStringLiteral("場所")));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), QStringLiteral("場所"), 10000);
    QCOMPARE(model->property("backCount").toInt(), 1);
    QCOMPARE(model->property("forwardCount").toInt(), 0);
    QCOMPARE(popup_stack().size(), qsizetype(1));

    // The English gloss has no Japanese scan: the card stays as it is.
    QVERIFY(QMetaObject::invokeMethod(model, "navigateBack"));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), kWord, 10000);
    QVERIFY(click_popup_word(card, QStringLiteral("school")));
    QTest::qWait(300);
    QCOMPARE(shown_expression(card), kWord);
    QCOMPARE(model->property("backCount").toInt(), 0);
    QCOMPARE(model->property("forwardCount").toInt(), 1);
    QCOMPARE(popup_stack().size(), qsizetype(1));
}

// The chevrons move through the selection steps: back restores the previous
// content, forward the next; Close closes the card.
void ReaderPresentationTest::back_and_forward_restore_each_step() {
    auto settings = base_settings();
    settings.popup_action_bar = true;
    QVERIFY(apply_settings(settings));
    open_lookup();
    QTRY_COMPARE(popup_stack().size(), qsizetype(1));
    QQuickItem* card = popup_stack().first();
    QObject* model = popup_model_of(card);
    QVERIFY(click_popup_word(card, QStringLiteral("生徒")));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), QStringLiteral("生徒"), 10000);

    click(item_named(card, QStringLiteral("lookupBackButton")));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), kWord, 10000);
    QCOMPARE(model->property("backCount").toInt(), 0);
    QCOMPARE(model->property("forwardCount").toInt(), 1);
    QQuickItem* web = popup_web(card);
    QCOMPARE(
        popup_js(web, QStringLiteral("backStack.length + ',' + forwardStack.length")).toString(),
        QStringLiteral("0,1"));
    // The step the selection came from shows no stale selection.
    QCOMPARE(popup_js(web, QStringLiteral("window.hoshiSelection.selection === null")).toString(),
             QStringLiteral("true"));

    click(item_named(card, QStringLiteral("lookupForwardButton")));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), QStringLiteral("生徒"), 10000);
    QCOMPARE(model->property("backCount").toInt(), 1);
    QCOMPARE(model->property("forwardCount").toInt(), 0);

    click(item_named(card, QStringLiteral("lookupCloseButton")));
    QTRY_COMPARE(popup_stack().size(), qsizetype(0));
    QCOMPARE(model->property("backCount").toInt(), 0);
}

// The card keeps the root's layout flags at every step.
void ReaderPresentationTest::a_nested_step_keeps_the_card_layout() {
    auto settings = base_settings();
    settings.popup_full_width = true;
    settings.vertical_writing = true;
    QVERIFY(apply_settings(settings));
    open_lookup();
    QTRY_COMPARE(popup_stack().size(), qsizetype(1));
    QQuickItem* card = popup_stack().first();
    QVERIFY(card->property("fullWidth").toBool());
    QVERIFY(card->property("vertical").toBool());
    const QRectF frame = scene_rect_of(card);
    QVERIFY(click_popup_word(card, QStringLiteral("生徒")));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), QStringLiteral("生徒"), 10000);
    QCOMPARE(popup_stack().size(), qsizetype(1));
    QVERIFY(card->property("fullWidth").toBool());
    QVERIFY(card->property("vertical").toBool());
    QCOMPARE(scene_rect_of(card), frame);
}

// B5, B6, B7: PopupView.actionBar, historyBackButton, historyForwardButton and
// popup.js navigate: the bar appears with history, back and forward follow
// the counts at 0.3 and full opacity, and the buttons move the document.
void ReaderPresentationTest::chevrons_follow_the_popup_history() {
    open_lookup();
    QTRY_COMPARE(popup_stack().size(), qsizetype(1));
    QQuickItem* root = popup_stack().first();
    QObject* model = popup_model_of(root);
    QQuickItem* web = popup_web(root);
    QVERIFY(!shown(item_named(root, QStringLiteral("lookupActionBar"))));
    QVERIFY(!shown(item_named(root, QStringLiteral("lookupBackButton"))));

    make_popup_history(root);
    QTRY_COMPARE(model->property("backCount").toInt(), 1);
    QQuickItem* back = item_named(root, QStringLiteral("lookupBackButton"));
    QQuickItem* forward = item_named(root, QStringLiteral("lookupForwardButton"));
    QVERIFY2(shown(item_named(root, QStringLiteral("lookupActionBar"))),
             "history did not show the action bar");
    QVERIFY(shown(back));
    QVERIFY(shown(forward));
    QCOMPARE(back->opacity(), 1.0);
    QCOMPARE(forward->opacity(), 0.3);
    QVERIFY(shown(item_named(root, QStringLiteral("lookupCloseButton"))));
    // Back, forward, then Close, left to right.
    QVERIFY(scene_rect_of(back).right() <= scene_rect_of(forward).left());
    QVERIFY(scene_rect_of(forward).right() <=
            scene_rect_of(item_named(root, QStringLiteral("lookupCloseButton"))).left());

    // A disabled chevron does nothing.
    click(forward);
    QCOMPARE(model->property("forwardCount").toInt(), 0);

    click(back);
    QTRY_COMPARE(model->property("backCount").toInt(), 0);
    QCOMPARE(model->property("forwardCount").toInt(), 1);
    QCOMPARE(back->opacity(), 0.3);
    QCOMPARE(forward->opacity(), 1.0);
    QCOMPARE(
        popup_js(web, QStringLiteral("backStack.length + ',' + forwardStack.length")).toString(),
        QStringLiteral("0,1"));
    click(back);
    QCOMPARE(model->property("forwardCount").toInt(), 1);

    click(forward);
    QTRY_COMPARE(model->property("forwardCount").toInt(), 0);
    QCOMPARE(model->property("backCount").toInt(), 1);
    QCOMPARE(
        popup_js(web, QStringLiteral("backStack.length + ',' + forwardStack.length")).toString(),
        QStringLiteral("1,0"));

    // A new root lookup resets the history and the bar goes with it.
    open_lookup();
    QTRY_COMPARE(popup_model_of(popup_stack().first())->property("backCount").toInt(), 0);
    QTRY_VERIFY(!shown(item_named(popup_stack().first(), QStringLiteral("lookupActionBar"))));
}

// B8, B13: the chevrons stay whole inside the card, clear of Close and of the
// Sasayaki controls, at the default and at the narrowest popup width.
void ReaderPresentationTest::chevrons_stay_whole_beside_the_sasayaki_controls() {
    auto settings = base_settings();
    settings.popup_action_bar = true;
    QVERIFY(apply_settings(settings));
    SasayakiViewModel* player = nullptr;
    load_matched_audio(player);
    QVERIFY(player != nullptr);

    for (const int width : {320, 100}) {
        settings.popup_width = width;
        QVERIFY(apply_settings(settings));
        open_lookup();
        QTRY_COMPARE(popup_stack().size(), qsizetype(1));
        QQuickItem* surface = popup_stack().first();
        make_popup_history(surface);
        QTRY_VERIFY(popup_model_of(surface)->property("backCount").toInt() == 1);
        QTest::qWait(100);
        const QList<QQuickItem*> controls{
            item_named(surface, QStringLiteral("lookupBackButton")),
            item_named(surface, QStringLiteral("lookupForwardButton")),
            item_named(surface, QStringLiteral("lookupCloseButton")),
            item_named(surface, QStringLiteral("lookupSasayakiReplay")),
            item_named(surface, QStringLiteral("lookupSasayakiPlayback")),
            item_named(surface, QStringLiteral("lookupSasayakiJump"))};
        for (QQuickItem* control : controls) {
            QVERIFY2(shown(control), qPrintable(QString::number(width)));
            const QRectF rect =
                control->mapRectToItem(surface, QRectF(0, 0, control->width(), control->height()));
            QVERIFY2(rect.width() > 0 && rect.left() >= 0 && rect.right() <= surface->width(),
                     qPrintable(control->objectName() + QString::number(width)));
            for (QQuickItem* other : controls) {
                QVERIFY2(other == control ||
                             !scene_rect_of(control).intersects(scene_rect_of(other)),
                         qPrintable(control->objectName() + QStringLiteral(" overlaps ") +
                                    other->objectName() + QString::number(width)));
            }
        }
        // Each chevron click reaches the chevron, not a neighbour.
        click(controls.at(0));
        QTRY_COMPARE(popup_model_of(surface)->property("forwardCount").toInt(), 1);
        QVERIFY(!player->playing());
        click(controls.at(2));
        QTRY_COMPARE(popup_stack().size(), qsizetype(0));
    }
}

// B1, B4, D5: the card keeps the root lookup's Sasayaki controls at every
// step, under the root's rule (a cue and audio), an owner decision beyond
// Swift, where the child popup has no cue and no controls. They act on the
// root cue: Replay plays it. A note mined at a nested step still carries no
// cue: the step's mining model asks for no cue clip and the {sasayaki-audio}
// field stays empty. The card records only the root's pause, and closing it
// from a nested step resumes that pause.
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
    const QRectF controls_rect = scene_rect_of(controls);

    QVERIFY(click_popup_word(card, QStringLiteral("生徒")));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), QStringLiteral("生徒"), 10000);
    QVERIFY(shown(controls));
    QVERIFY(card->property("hasPopupCue").toBool());
    QCOMPARE(scene_rect_of(controls), controls_rect);
    QVERIFY(!player->playing());

    click(item_named(card, QStringLiteral("lookupBackButton")));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), kWord, 10000);
    QVERIFY(shown(controls));
    click(item_named(card, QStringLiteral("lookupForwardButton")));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), QStringLiteral("生徒"), 10000);
    QVERIFY(shown(controls));
    QTest::qWait(300);
    QVERIFY2(!player->playing(), "moving through the steps resumed Sasayaki");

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

// B3: a tap inside the card that hits no word keeps the step it shows; a tap
// outside the card closes it, and the next root lookup starts a new history.
void ReaderPresentationTest::a_tap_on_no_word_keeps_the_step_and_outside_closes_the_card() {
    open_lookup();
    QTRY_COMPARE(popup_stack().size(), qsizetype(1));
    QQuickItem* card = popup_stack().first();
    QObject* model = popup_model_of(card);
    QVERIFY(click_popup_word(card, QStringLiteral("生徒")));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(card), QStringLiteral("生徒"), 10000);

    // The entry heading is no lookup target.
    QRectF heading;
    QVERIFY(QTest::qWaitFor(
        [&] {
            return popup_word_rect(card, QStringLiteral(".entry"), QStringLiteral("生"), &heading);
        },
        10000));
    click_at(heading.center());
    QTest::qWait(300);
    QCOMPARE(popup_stack().size(), qsizetype(1));
    QCOMPARE(model->property("backCount").toInt(), 1);
    QCOMPARE(shown_expression(card), QStringLiteral("生徒"));

    send(*reader_, QStringLiteral("tapOutside"), {{"token", revision(*reader_)}});
    QTRY_COMPARE(popup_stack().size(), qsizetype(0));
    open_lookup();
    QTRY_COMPARE(popup_stack().size(), qsizetype(1));
    QCOMPARE(model->property("backCount").toInt(), 0);
    QCOMPARE(model->property("forwardCount").toInt(), 0);
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(popup_stack().first()), kWord, 10000);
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
