// SPDX-License-Identifier: GPL-3.0-or-later
//
// Flow, nested: open an EPUB, look up a word, look up a word inside the
// popup card and add the card of each step.
//
// The real ReaderPage runs with the real popup documents; the reader's
// textSelected message and a real mouse click inside the card drive the
// lookups, and the card's own mining script posts each note to a loopback
// AnkiConnect stub.
//
// A selection inside the card looks the text up in the same card as one more
// history step, and Back and Forward move through the steps. A nested step's
// note carries the selection's sentence and entry, the root step's note the
// reader's.

#include "views/dictionary/audio_scheme_handler.h"
#include "views/reader/reader_scheme_handler.h"
#include "viewmodels/anki/anki_settings_view_model.h"
#include "viewmodels/anki/mining_view_model.h"
#include "viewmodels/reader/reader_view_model.h"

#include <QFile>
#include <QGuiApplication>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTcpServer>
#include <QTest>
#include <QUrl>
#include <QUrlQuery>
#include <QWebEngineProfile>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <clocale>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>

#include "anki_stub.h"
#include "data_root.h"
#include "epub_fixture.h"
#include "lookup_card_probe.h"
#include "setup_step.h"
#include "yomitan_fixture.h"

#include "models/profiles/reader_settings.h"
#include "services/anki/anki_config.h"
#include "services/anki/duplicate_lookup.h"
#include "services/dictionary/dictionary_store.h"
#include "services/profiles/profile_repository.h"
#include "services/settings/settings_store.h"
#include "services/storage/app_paths.h"
#include "../support/quick_items.h"
#include "../support/reader_import.h"
#include "../support/qml_test_app.h"
#include "../reader/reader_book_fixture.h"

using niratan::test::AnkiStub;
using niratan::test::find_named;
using niratan::test::shown;
using niratan::viewmodels::AnkiSettingsViewModel;
using niratan::viewmodels::MiningViewModel;
using niratan::viewmodels::ReaderViewModel;

namespace {

const QString kSentence = QStringLiteral("今日は学校に行きます。");
const QString kWord = QStringLiteral("学校");
const QString kChildWord = QStringLiteral("生徒");

using niratan::test::revision;
using niratan::test::send;

// 学校 names 生徒 in its glossary and 生徒 has an entry of its own.
bool install_dictionary(const std::filesystem::path& data_root) {
    const auto zip = data_root / "nested_dictionary.zip";
    try {
        niratan::test::write_stored_zip(
            zip,
            {{"index.json", niratan::test::minimal_index(QStringLiteral("Probe"))},
             {"term_bank_1.json",
              QByteArrayLiteral(R"([["学校","がっこう","","",0,["school","生徒の学ぶ場所"],1,""],)"
                                R"(["生徒","せいと","","",0,["student"],2,""]])")}});
    } catch (const std::exception&) {
        return false;
    }
    return niratan::dictionary::DictionaryStore(niratan::storage::dictionaries_root())
        .import_zip(zip)
        .ok;
}

using niratan::test::find_type;
using niratan::test::web_view_in;

}  // namespace

class FlowLookupNestedTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void cleanupTestCase();
    void look_up_a_word_inside_the_card_and_mine_each_step();
    void closing_the_card_keeps_a_nested_mine_in_its_duplicate_check();
    void an_unreachable_audio_source_still_sends_the_card();
    void a_selection_while_word_audio_loads_keeps_the_mine_on_its_step();
    void unloading_the_dictionary_page_keeps_its_mine_in_its_duplicate_check();

   private:
    void open_reader_page();
    void close_reader_page();
    void open_card(QQuickItem*& card);
    void open_nested_step(QQuickItem*& card);
    void close_card(QQuickItem* card);
    void click_control(QQuickItem* card, const char* name);
    void hold_a_root_mine_and_select(QQuickItem*& card, MiningViewModel*& root,
                                     MiningViewModel*& shown_step);
    int added_notes() const;
    void expect_one_note(const QString& expression);
    void wait_for_own_duplicate_check(QQuickItem* view);
    QList<QQuickItem*> stack() const;
    QString page_value(QQuickItem* surface, const QString& expression);
    bool click_popup_word(QQuickItem* surface, const QString& text);
    QJsonObject mine_from(QQuickItem* surface);

    AnkiStub anki_;
    ReaderViewModel* reader_ = nullptr;
    QQmlEngine engine_;
    std::unique_ptr<QQuickWindow> window_;
    std::unique_ptr<QObject> object_;
    QQuickItem* page_ = nullptr;
    int token_ = 0;
};

void FlowLookupNestedTest::initTestCase() {
    QWebEngineProfile* profile = QWebEngineProfile::defaultProfile();
    profile->installUrlSchemeHandler("audio", new niratan::ui::AudioSchemeHandler(profile));
    reader_ = ReaderViewModel::instance(0);
    QVERIFY(install_dictionary(niratan::storage::data_root()));
    QVERIFY(niratan::test::write_epub(niratan::storage::data_root() / "nested.epub", "読書の本",
                                      kSentence.toStdString(), "二章目です。"));
    anki_.responses["version"] = {{"result", 6}};
    anki_.responses["deckNames"] = {{"result", QJsonArray{"Default", "Mining"}}};
    anki_.responses["modelNames"] = {{"result", QJsonArray{"Lapis"}}};
    anki_.model_field_responses["Lapis"] = {
        {"result", QJsonArray{"Expression", "Sentence", "Definition"}}};

    // Anki settings as the user saves them: deck, note type and mappings.
    const std::filesystem::path data_root = niratan::storage::data_root();
    {
        niratan::profiles::ProfileRepository profiles{data_root};
        niratan::anki::AnkiConfigStore store{data_root, profiles};
        store.settings().transport->url = anki_.url();
        QVERIFY(store.save().ok);
    }
    {
        AnkiSettingsViewModel settings;
        settings.open();
        QTRY_VERIFY_WITH_TIMEOUT(settings.connected(), 3000);
        settings.fetchMetadata();
        QTRY_VERIFY_WITH_TIMEOUT(!settings.busy(), 3000);
        settings.setSelectedDeck(QStringLiteral("Mining"));
        settings.setSelectedNoteType(QStringLiteral("Lapis"));
        settings.setFieldMapping(QStringLiteral("Expression"), QStringLiteral("{expression}"));
        settings.setFieldMapping(QStringLiteral("Sentence"), QStringLiteral("{sentence}"));
        settings.setFieldMapping(QStringLiteral("Definition"), QStringLiteral("{glossary}"));
        settings.setCheckAllModels(false);
        settings.close();
    }
}

void FlowLookupNestedTest::cleanupTestCase() {
    object_.reset();
    window_.reset();
    if (reader_ != nullptr) {
        reader_->closeBook();
    }
}

QList<QQuickItem*> FlowLookupNestedTest::stack() const {
    return niratan::test::shown_named(page_, QStringLiteral("readerLookupSurface"));
}

// A callback-free read of a popup document: the page answers through its title.
QString FlowLookupNestedTest::page_value(QQuickItem* surface, const QString& expression) {
    return niratan::test::page_value(web_view_in(surface), expression, token_);
}

// A real click on the first character of `text` in a glossary of the popup.
bool FlowLookupNestedTest::click_popup_word(QQuickItem* surface, const QString& text) {
    const std::optional<QRectF> word =
        niratan::test::glossary_word_rect(web_view_in(surface), text, token_);
    if (!word.has_value()) {
        return false;
    }
    QTest::mouseClick(window_.get(), Qt::LeftButton, Qt::NoModifier, word->center().toPoint());
    return true;
}

// The popup's own mining script posts the card; the stub keeps the addNote.
QJsonObject FlowLookupNestedTest::mine_from(QQuickItem* surface) {
    return niratan::test::mine_entry_at_zero(web_view_in(surface), anki_);
}

// The book open in a real ReaderPage, shared by the tests that look up in the
// reader; a test that runs alone opens it itself.
void FlowLookupNestedTest::open_reader_page() {
    if (page_ != nullptr) {
        return;
    }
    const std::filesystem::path data_root = niratan::storage::data_root();

    // The popup action bar gives every popup a Close control; openBook reads it.
    auto reader_settings = niratan::profiles::default_reader_settings();
    reader_settings.popup_action_bar = true;
    auto settings_store = niratan::settings::SettingsStore::create();
    QVERIFY(settings_store);
    QVERIFY(settings_store->save_active_reader(reader_settings) ==
            niratan::settings::StoreError::none);

    const QUrl source =
        QUrl::fromLocalFile(QString::fromStdString((data_root / "nested.epub").string()));
    QVERIFY(niratan::test::import_and_open(*reader_, source));
    reader_->setReaderActive(true);
    send(*reader_, QStringLiteral("restoreCompleted"), {{"token", revision(*reader_)}});
    QVERIFY(!reader_->restoring());

    window_ = std::make_unique<QQuickWindow>();
    window_->resize(1100, 760);
    QQmlComponent component(
        &engine_, QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/pages/ReaderPage.qml")));
    QVERIFY2(!component.isError(), qPrintable(component.errorString()));
    object_.reset(component.beginCreate(engine_.rootContext()));
    page_ = qobject_cast<QQuickItem*>(object_.get());
    QVERIFY(page_ != nullptr);
    page_->setParentItem(window_->contentItem());
    page_->setSize(QSizeF(1100, 760));
    component.completeCreate();
    window_->show();
    QVERIFY(QTest::qWaitForWindowExposed(window_.get()));
    // The page's chapter view starts a restore the chapter script would answer.
    if (reader_->restoring()) {
        send(*reader_, QStringLiteral("restoreCompleted"), {{"token", revision(*reader_)}});
    }
    QVERIFY(!reader_->restoring());
}

// Destroys the ReaderPage and its mining models, so no host of the reader
// keeps the shared mining backend alive.
void FlowLookupNestedTest::close_reader_page() {
    object_.reset();
    window_.reset();
    page_ = nullptr;
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

// The reader's selection opens the card at its root step.
void FlowLookupNestedTest::open_card(QQuickItem*& card) {
    QVERIFY(page_ != nullptr);
    // The reader's selection message, as the chapter script sends it.
    send(*reader_, QStringLiteral("textSelected"),
         {{"token", revision(*reader_)},
          {"text", kWord},
          {"sentence", kSentence},
          {"rect", QJsonObject{{"x", 100}, {"y", 100}, {"width", 30}, {"height", 30}}},
          {"normalizedOffset", 3},
          {"miningContext",
           QJsonObject{{"currentIndex", 0},
                       {"sentences", QJsonArray{QJsonObject{{"id", "0"}, {"text", kSentence}}}}}}});
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(1), 10000);
    card = stack().first();
}

// The card at its root step, and a real click on a glossary word inside it
// opens the nested step.
void FlowLookupNestedTest::open_nested_step(QQuickItem*& card) {
    NIRATAN_SETUP(open_card(card));
    QObject* model = card->property("popupModel").value<QObject*>();
    QVERIFY(model != nullptr);

    QVERIFY2(click_popup_word(card, kChildWord), "the popup never showed the glossary word");
    QTRY_COMPARE_WITH_TIMEOUT(
        page_value(card, QStringLiteral("window.lookupEntries?.[0]?.expression")), kChildWord,
        10000);
    QCOMPARE(stack().size(), qsizetype(1));
    QCOMPARE(model->property("backCount").toInt(), 1);
}

// A real click on the card's Close control closes it from any step.
void FlowLookupNestedTest::close_card(QQuickItem* card) {
    NIRATAN_SETUP(click_control(card, "lookupCloseButton"));
    QTRY_COMPARE(stack().size(), qsizetype(0));
}

// A real click on the card's control named `name`.
void FlowLookupNestedTest::click_control(QQuickItem* card, const char* name) {
    QQuickItem* control = find_named(card, QString::fromLatin1(name));
    QVERIFY(shown(control));
    QTest::mouseClick(
        window_.get(), Qt::LeftButton, Qt::NoModifier,
        control->mapToScene(QPointF(control->width() / 2, control->height() / 2)).toPoint());
}

int FlowLookupNestedTest::added_notes() const {
    return static_cast<int>(anki_.actions().count(QStringLiteral("addNote")));
}

// A shown entry asks for its duplicate check itself and enables its mine button
// with the answer. Only then is the next check the mine's own.
void FlowLookupNestedTest::wait_for_own_duplicate_check(QQuickItem* view) {
    const QString enabled = QStringLiteral(
        "document.querySelector('.button-slot[data-kind=\"mine\"]')?.dataset.enabled");
    QTRY_COMPARE_WITH_TIMEOUT(niratan::test::page_value(view, enabled, token_),
                              QStringLiteral("true"), 10000);
}

// The held reply lets the add go out: one note, for `expression`. The caller
// counts again once the mine has finished.
void FlowLookupNestedTest::expect_one_note(const QString& expression) {
    anki_.release_response();
    QTRY_COMPARE_WITH_TIMEOUT(added_notes(), 1, 10000);
    const QJsonObject note = anki_.params(QStringLiteral("addNote")).value("note").toObject();
    QCOMPARE(note.value("fields").toObject().value("Expression").toString(), expression);
}

// Select in the reader, select inside the card, mine the
// nested step's note, go back and mine the root step's note, go forward and
// mine the nested step's note again, then close the card.
void FlowLookupNestedTest::look_up_a_word_inside_the_card_and_mine_each_step() {
    NIRATAN_SETUP(open_reader_page());
    QQuickItem* card = nullptr;
    NIRATAN_SETUP(open_nested_step(card));

    // The nested step's note: its own entry and its own sentence from the
    // card's document, never the reader's sentence.
    const auto check_nested = [&](const QJsonObject& note) {
        QVERIFY2(!note.isEmpty(), "the nested step's mine never reached Anki");
        const QJsonObject fields = note.value("fields").toObject();
        QCOMPARE(fields.value("Expression").toString(), kChildWord);
        QVERIFY(fields.value("Sentence")
                    .toString()
                    .contains(QStringLiteral("<b>") + kChildWord + QStringLiteral("</b>")));
        QVERIFY(!fields.value("Sentence").toString().contains(QStringLiteral("今日")));
        QVERIFY(fields.value("Definition").toString().contains(QStringLiteral("student")));
    };
    check_nested(mine_from(card));
    if (QTest::currentTestFailed()) {
        return;
    }
    // The page's toast shows the result of the last command from any step.
    QQuickItem* toast = find_type(page_, QLatin1StringView("AnkiMiningToast"));
    QVERIFY(toast != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(toast->property("displayedStatus").toString(),
                              QStringLiteral("added"), 5000);
    anki_.responses["addNote"] = {{"error", "Card failed"}};

    // Back at the root step, the note carries the reader's sentence and entry.
    NIRATAN_SETUP(click_control(card, "lookupBackButton"));
    QTRY_COMPARE_WITH_TIMEOUT(
        page_value(card, QStringLiteral("window.lookupEntries?.[0]?.expression")), kWord, 10000);
    const QJsonObject root_note = mine_from(card);
    QVERIFY2(!root_note.isEmpty(), "the root step's mine never reached Anki");
    const QJsonObject root_fields = root_note.value("fields").toObject();
    QCOMPARE(root_fields.value("Expression").toString(), kWord);
    QCOMPARE(root_fields.value("Sentence").toString(),
             QStringLiteral("今日は<b>学校</b>に行きます。"));
    QVERIFY(root_fields.value("Definition").toString().contains(QStringLiteral("school")));
    QTRY_COMPARE_WITH_TIMEOUT(toast->property("displayedStatus").toString(),
                              QStringLiteral("failed"), 5000);

    // Forward again: the nested step's context comes back with it.
    NIRATAN_SETUP(click_control(card, "lookupForwardButton"));
    QTRY_COMPARE_WITH_TIMEOUT(
        page_value(card, QStringLiteral("window.lookupEntries?.[0]?.expression")), kChildWord,
        10000);
    check_nested(mine_from(card));

    // Close closes the card from any step.
    NIRATAN_SETUP(click_control(card, "lookupCloseButton"));
    QTRY_COMPARE(stack().size(), qsizetype(0));
}

// A mine goes on after its preflight whether or not the popup is still shown:
// closing the card while the nested step's mine waits for
// canAddNotesWithErrorDetail still adds exactly one note, and its result
// reaches the page's toast.
void FlowLookupNestedTest::closing_the_card_keeps_a_nested_mine_in_its_duplicate_check() {
    anki_.responses["addNote"] = {{"result", niratan::test::added_id}};
    NIRATAN_SETUP(open_reader_page());
    QQuickItem* card = nullptr;
    NIRATAN_SETUP(open_nested_step(card));
    const auto step_models = page_->findChildren<MiningViewModel*>().size();

    NIRATAN_SETUP(wait_for_own_duplicate_check(web_view_in(card)));
    anki_.requests.clear();
    anki_.deferred_action = QStringLiteral("canAddNotesWithErrorDetail");
    QMetaObject::invokeMethod(web_view_in(card), "runJavaScript",
                              Q_ARG(QString, QStringLiteral("mineEntryAtIndex(0);")));
    QTRY_VERIFY_WITH_TIMEOUT(anki_.deferred_socket != nullptr, 10000);
    anki_.deferred_action.clear();

    NIRATAN_SETUP(close_card(card));
    // The nested step's model is gone before its duplicate check answers.
    QTRY_COMPARE(page_->findChildren<MiningViewModel*>().size(), step_models - 1);

    auto* toast_mining = page_->property("toastMining").value<MiningViewModel*>();
    QVERIFY(toast_mining != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(toast_mining->toast_status() != QStringLiteral("added"), 5000);
    NIRATAN_SETUP(expect_one_note(kChildWord));
    // The page's toast shows the result of the released step's mine.
    QTRY_COMPARE_WITH_TIMEOUT(toast_mining->toast_status(), QStringLiteral("added"), 5000);
    QCOMPARE(added_notes(), 1);
}

// Leaving the Dictionary section destroys its page (MainWindow's
// detailLoader); a mine from its results still waiting for
// canAddNotesWithErrorDetail adds exactly one note.
void FlowLookupNestedTest::unloading_the_dictionary_page_keeps_its_mine_in_its_duplicate_check() {
    // No other host may keep the shared backend alive for the page's mine.
    close_reader_page();
    QQuickWindow window;
    window.resize(960, 640);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QQmlComponent component(
        &engine_, QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/pages/DictionaryPage.qml")));
    QVERIFY2(!component.isError(), qPrintable(component.errorString()));
    std::unique_ptr<QObject> object(component.beginCreate(engine_.rootContext()));
    auto* page = qobject_cast<QQuickItem*>(object.get());
    QVERIFY(page != nullptr);
    page->setParentItem(window.contentItem());
    page->setSize(QSizeF(960, 640));
    component.completeCreate();

    QMetaObject::invokeMethod(page, "search", Q_ARG(QVariant, QVariant(kWord)));
    auto* results = page->findChild<QQuickItem*>(QStringLiteral("results"));
    QVERIFY(results != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(
        niratan::test::page_value(results, QStringLiteral("window.lookupEntries?.[0]?.expression"),
                                  token_),
        kWord, 10000);

    anki_.responses["addNote"] = {{"result", niratan::test::added_id}};
    // A successful add writes the saved words, so the mine has finished once
    // the word is there; an earlier test may already have saved it.
    const std::filesystem::path data_root = niratan::storage::data_root();
    std::filesystem::remove(niratan::anki::saved_words_path(data_root));
    NIRATAN_SETUP(wait_for_own_duplicate_check(results));
    anki_.requests.clear();
    anki_.deferred_action = QStringLiteral("canAddNotesWithErrorDetail");
    QMetaObject::invokeMethod(results, "runJavaScript",
                              Q_ARG(QString, QStringLiteral("mineEntryAtIndex(0);")));
    QTRY_VERIFY_WITH_TIMEOUT(anki_.deferred_socket != nullptr, 10000);
    anki_.deferred_action.clear();

    object.reset();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    NIRATAN_SETUP(expect_one_note(kWord));
    QTRY_VERIFY_WITH_TIMEOUT(
        niratan::anki::load_saved_words(data_root).contains(kWord.toStdString()), 5000);
    QCOMPARE(added_notes(), 1);
}

// The root step's mine waits for its word audio (window.releaseAudio()
// answers it) while a selection inside the card shows a nested step.
void FlowLookupNestedTest::hold_a_root_mine_and_select(QQuickItem*& card, MiningViewModel*& root,
                                                       MiningViewModel*& shown_step) {
    NIRATAN_SETUP(open_reader_page());
    NIRATAN_SETUP(open_card(card));
    QTRY_COMPARE_WITH_TIMEOUT(
        page_value(card, QStringLiteral("window.lookupEntries?.[0]?.expression")), kWord, 10000);
    root = card->property("miningModel").value<MiningViewModel*>();
    QVERIFY(root != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(root->toast_status().isEmpty(), 5000);

    anki_.requests.clear();
    QMetaObject::invokeMethod(web_view_in(card), "runJavaScript",
                              Q_ARG(QString, QStringLiteral(R"JS(
        window.needsAudio = true;
        window.audioSources = ['held'];
        window.fetchAudioSources = () => new Promise(resolve => {
            window.releaseAudio = () => resolve([]);
        });
        mineEntryAtIndex(0);
    )JS")));
    QTRY_COMPARE_WITH_TIMEOUT(page_value(card, QStringLiteral("typeof window.releaseAudio")),
                              QStringLiteral("function"), 10000);

    QVERIFY2(click_popup_word(card, kChildWord), "the popup never showed the glossary word");
    QTRY_COMPARE_WITH_TIMEOUT(
        page_value(card, QStringLiteral("window.lookupEntries?.[0]?.expression")), kChildWord,
        10000);
    shown_step = card->property("activeMining").value<MiningViewModel*>();
    QVERIFY(shown_step != nullptr && shown_step != root);
}

// Nothing listens at the word's audio source, as with a local audio server
// that is not running: the card goes out without its sound.
void FlowLookupNestedTest::an_unreachable_audio_source_still_sends_the_card() {
    quint16 closed_port = 0;
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        closed_port = server.serverPort();
    }
    anki_.responses["addNote"] = {{"result", niratan::test::added_id}};
    QQuickItem* card = nullptr;
    NIRATAN_SETUP(open_reader_page());
    NIRATAN_SETUP(open_card(card));
    NIRATAN_SETUP(wait_for_own_duplicate_check(web_view_in(card)));
    anki_.requests.clear();
    QMetaObject::invokeMethod(
        web_view_in(card), "runJavaScript",
        Q_ARG(QString,
              QStringLiteral("window.needsAudio = true;"
                             "window.audioSources = ['http://127.0.0.1:%1/?term={term}'];"
                             "mineEntryAtIndex(0);")
                  .arg(closed_port)));
    QTRY_COMPARE_WITH_TIMEOUT(added_notes(), 1, 5000);
    const QJsonObject note = anki_.params(QStringLiteral("addNote")).value("note").toObject();
    QCOMPARE(note.value("fields").toObject().value("Expression").toString(), kWord);
    NIRATAN_SETUP(close_card(card));
}

// A mine uses the context of the popup the command came from. A selection
// inside the card while the mine's word audio loads shows a nested step; the
// root step's mine still carries the reader's sentence and answers through the
// root step's model and the page's toast.
void FlowLookupNestedTest::a_selection_while_word_audio_loads_keeps_the_mine_on_its_step() {
    anki_.responses["addNote"] = {{"result", niratan::test::added_id}};
    QQuickItem* card = nullptr;
    MiningViewModel* root = nullptr;
    MiningViewModel* shown_step = nullptr;
    NIRATAN_SETUP(hold_a_root_mine_and_select(card, root, shown_step));

    page_value(card, QStringLiteral("window.releaseAudio()"));
    QTRY_COMPARE_WITH_TIMEOUT(added_notes(), 1, 10000);
    const QJsonObject fields =
        anki_.params(QStringLiteral("addNote")).value("note").toObject().value("fields").toObject();
    QCOMPARE(fields.value("Expression").toString(), kWord);
    QCOMPARE(fields.value("Sentence").toString(), QStringLiteral("今日は<b>学校</b>に行きます。"));
    QTRY_COMPARE_WITH_TIMEOUT(root->toast_status(), QStringLiteral("added"), 5000);
    QVERIFY(shown_step->toast_status() != QStringLiteral("added"));
    QQuickItem* toast = find_type(page_, QLatin1StringView("AnkiMiningToast"));
    QVERIFY(toast != nullptr);
    QTRY_COMPARE(toast->property("status").toString(), QStringLiteral("added"));

    NIRATAN_SETUP(close_card(card));
}

int main(int argc, char* argv[]) {
    niratan::ui::register_popup_url_schemes();
    niratan::ui::register_reader_url_schemes();
    QtWebEngineQuick::initialize();
    niratan::test::TempDataRoot data_root;
    if (!data_root.isValid()) {
        return 1;
    }
    QGuiApplication app(argc, argv);
    niratan::test::configure_qml_test_app();
    FlowLookupNestedTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_flow_lookup_nested.moc"
