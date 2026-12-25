// SPDX-License-Identifier: GPL-3.0-or-later
//
// The lookup card over the dictionary page. A selection inside the card looks
// the text up in the same card as one more step of its history, so the page
// shows at most one card, and its action bar shows while popupActionBar is on
// or it has history.
//
// The real MainWindow shows the Dictionary section. A search fills the results
// document (objectName results); real mouse events click a word inside it and
// then inside the card it opens. The card is the dictionaryLookupSurface item;
// its action bar holds lookupBackButton, lookupForwardButton and
// lookupCloseButton.

#include "models/profiles/reader_settings.h"
#include "services/anki/anki_config.h"
#include "services/dictionary/dictionary_store.h"
#include "services/profiles/profile_repository.h"
#include "services/settings/settings_store.h"
#include "services/storage/app_paths.h"
#include "viewmodels/settings/settings_view_model.h"

#include "../dictionary/lookup_card_probe.h"
#include "../dictionary/yomitan_fixture.h"
#include "anki_stub.h"
#include "data_root.h"
#include "../support/quick_items.h"
#include "../support/qml_test_app.h"

#include <QGuiApplication>
#include <QInputMethodEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTest>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <clocale>
#include <filesystem>
#include <memory>
#include <optional>

using niratan::test::AnkiStub;
using niratan::test::find_named;
using niratan::test::shown;

class DictionaryNestedLookupTest : public QObject {
    Q_OBJECT

   private slots:
    void a_results_word_opens_the_card_and_a_card_word_looks_up_in_place();
    void a_late_note_button_returns_with_its_step();
    void open_results_follow_a_theme_change();
    void the_next_word_replaces_the_searched_one();
    void a_results_word_is_marked_until_escape_closes_the_card();
    void the_card_shows_its_own_menu_and_audio_error();
    void escape_closes_the_card_over_the_words_sheet();

   private:
    // A key as the platform delivers it, with its text.
    void press(Qt::Key key, const QString& text);
    // The first box `selector` has in the document, in scene coordinates.
    QPointF element_point(QQuickItem* view, const QString& selector);
    QStringList menu_items() const;
    bool open_page(bool action_bar);
    bool search(const QString& text);
    QList<QQuickItem*> stack() const;
    QString page_value(QQuickItem* view, const QString& expression);
    bool click_word(QQuickItem* view, const QString& text, QRectF* rect = nullptr);
    void click_scene(QPointF point);
    bool click_slot(QQuickItem* view, const QString& kind);
    QString note_buttons(QQuickItem* view);
    QString shown_expression(QQuickItem* view);

    std::unique_ptr<niratan::test::TempDataRoot> root_;
    std::unique_ptr<QQmlApplicationEngine> engine_;
    QQuickWindow* window_ = nullptr;
    QQuickItem* results_ = nullptr;
    QObject* model_ = nullptr;
    QJsonObject mine_from(QQuickItem* view);
    AnkiStub anki_;
    int token_ = 0;
};

namespace {

using niratan::test::web_view_in;

QObject* popup_model_of(QQuickItem* surface) {
    return surface->property("popupModel").value<QObject*>();
}

QRectF scene_rect_of(QQuickItem* item) {
    return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
}

// 星 names 空, 空 names 座, and 未登録語 has no entry.
bool import_dictionary(const QString& folder) {
    const auto zip = std::filesystem::path(folder.toStdString()) / "dictionary.zip";
    niratan::test::write_stored_zip(
        zip,
        {{QStringLiteral("index.json"), niratan::test::minimal_index(QStringLiteral("Probe"))},
         {QStringLiteral("term_bank_1.json"),
          QByteArray(R"([["星","ほし","","n",0,["star","空の星座","未登録語"],1,""],)"
                     R"(["空","そら","","n",0,["sky","座の空"],2,""],)"
                     R"(["座","ざ","","n",0,["seat"],3,""]])")}});
    return niratan::dictionary::DictionaryStore(niratan::storage::dictionaries_root())
        .import_zip(zip)
        .ok;
}

}  // namespace

bool DictionaryNestedLookupTest::open_page(bool action_bar) {
    // The previous root restores the environment when it dies, so it goes first.
    root_.reset();
    root_ = std::make_unique<niratan::test::TempDataRoot>();
    if (!root_->isValid() || !import_dictionary(root_->path())) {
        return false;
    }
    auto store = niratan::settings::SettingsStore::create();
    if (!store) {
        return false;
    }
    auto settings = niratan::profiles::default_reader_settings();
    settings.popup_action_bar = action_bar;
    if (store->save_active_reader(settings) != niratan::settings::StoreError::none) {
        return false;
    }
    anki_.responses["version"] = {{"result", 6}};
    anki_.responses["deckNames"] = {{"result", QJsonArray{"Mining"}}};
    anki_.responses["modelNames"] = {{"result", QJsonArray{"Lapis"}}};
    anki_.model_field_responses["Lapis"] = {
        {"result", QJsonArray{"Expression", "Sentence", "Definition", "MiscInfo"}}};
    {
        const auto data_root = niratan::storage::data_root();
        niratan::profiles::ProfileRepository profiles{data_root};
        niratan::anki::AnkiConfigStore anki_store{data_root, profiles};
        anki_store.settings().transport->url = anki_.url();
        anki_store.settings().selected_deck = "Mining";
        anki_store.settings().selected_note_type = "Lapis";
        // The root step is mined again after Back; the duplicate gate would
        // stop that second card before it reaches the stub.
        anki_store.settings().allow_dupes = true;
        anki_store.settings().field_mappings = {{"Expression", "{expression}"},
                                                {"Sentence", "{sentence}"},
                                                {"Definition", "{glossary}"},
                                                {"MiscInfo", "{document-title}"}};
        if (!anki_store.save().ok) {
            return false;
        }
    }
    engine_ = std::make_unique<QQmlApplicationEngine>();
    engine_->loadFromModule(QStringLiteral("Niratan"), QStringLiteral("MainWindow"));
    if (engine_->rootObjects().isEmpty()) {
        return false;
    }
    window_ = qobject_cast<QQuickWindow*>(engine_->rootObjects().constFirst());
    if (window_ == nullptr || !QTest::qWaitForWindowExposed(window_)) {
        return false;
    }
    window_->setProperty("sectionIndex", 2);
    return QTest::qWaitFor([&] {
        results_ = find_named(window_->contentItem(), QStringLiteral("results"));
        model_ = window_->findChild<QObject*>(QStringLiteral("popupModel"));
        return results_ != nullptr && model_ != nullptr;
    });
}

bool DictionaryNestedLookupTest::search(const QString& text) {
    QQuickItem* field = find_named(window_->contentItem(), QStringLiteral("field"));
    if (field == nullptr) {
        return false;
    }
    field->forceActiveFocus();
    field->setProperty("text", text);
    QTest::keyClick(window_, Qt::Key_Return);
    return QTest::qWaitFor([&] { return model_->property("hasResults").toBool(); }, 10000);
}

QList<QQuickItem*> DictionaryNestedLookupTest::stack() const {
    return niratan::test::shown_named(window_->contentItem(),
                                      QStringLiteral("dictionaryLookupSurface"));
}

// A callback-free read of a document: the page answers through its title.
QString DictionaryNestedLookupTest::page_value(QQuickItem* view, const QString& expression) {
    return niratan::test::page_value(view, expression, token_);
}

void DictionaryNestedLookupTest::click_scene(QPointF point) {
    QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, point.toPoint());
}

// A real click on the first entry's inline button of `kind` once enabled.
bool DictionaryNestedLookupTest::click_slot(QQuickItem* view, const QString& kind) {
    const QString script = QStringLiteral(R"JS((function() {
        const slot = document.querySelector('.button-slot[data-kind="%1"][data-entry-index="0"]');
        if (!slot || slot.hidden || slot.dataset.enabled !== 'true') return '';
        const box = slot.getBoundingClientRect();
        return JSON.stringify([box.x, box.y, box.width, box.height]);
    })())JS")
                               .arg(kind);
    QJsonArray box;
    if (!QTest::qWaitFor(
            [&] {
                box = QJsonDocument::fromJson(page_value(view, script).toUtf8()).array();
                return box.size() == 4;
            },
            10000)) {
        return false;
    }
    click_scene(view->mapToScene(QPointF(box.at(0).toDouble() + box.at(2).toDouble() / 2,
                                         box.at(1).toDouble() + box.at(3).toDouble() / 2)));
    return true;
}

// The note ids of every shown note button in the document, one per button.
QString DictionaryNestedLookupTest::note_buttons(QQuickItem* view) {
    return page_value(
        view,
        QStringLiteral("[...document.querySelectorAll('.button-slot[data-kind=\"viewNote\"]')]"
                       ".filter(slot => !slot.hidden).map(slot => slot.dataset.noteIds)"
                       ".join('|')"));
}

// A real click on the first character of `text` in a glossary of `view`.
bool DictionaryNestedLookupTest::click_word(QQuickItem* view, const QString& text, QRectF* rect) {
    const std::optional<QRectF> word = niratan::test::glossary_word_rect(view, text, token_);
    if (!word.has_value()) {
        return false;
    }
    if (rect != nullptr) {
        *rect = *word;
    }
    click_scene(word->center());
    return true;
}

// The popup's own mining script posts the card; the stub keeps the addNote.
QJsonObject DictionaryNestedLookupTest::mine_from(QQuickItem* view) {
    return niratan::test::mine_entry_at_zero(view, anki_);
}

// The expression of the first entry a document shows now.
QString DictionaryNestedLookupTest::shown_expression(QQuickItem* view) {
    return page_value(view, QStringLiteral("String(window.lookupEntries?.[0]?.expression ?? '')"));
}

// A results word opens the card instead of replacing the
// results; a word inside the card is looked up in the same card. Each
// step mines its own entry and sentence, the root step again after Back; the
// toast shows the result of the last command.
void DictionaryNestedLookupTest::a_results_word_opens_the_card_and_a_card_word_looks_up_in_place() {
    QVERIFY(open_page(true));
    QVERIFY(search(QStringLiteral("星")));
    const QString results_html = model_->property("html").toString();
    QVERIFY(stack().isEmpty());

    QVERIFY2(click_word(results_, QStringLiteral("空")), "the results never showed the word");
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(1), 10000);
    QQuickItem* card = stack().first();
    QQuickItem* view = web_view_in(card);
    QObject* card_model = popup_model_of(card);
    QCOMPARE(card_model->property("matchedText").toString(), QStringLiteral("空"));
    QCOMPARE(model_->property("html").toString(), results_html);
    QVERIFY(results_->isVisible());
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("空"), 10000);

    QQuickItem* toast = find_named(window_->contentItem(), QStringLiteral("miningToast"));
    QVERIFY(toast != nullptr);
    // The page itself has no source to name; the words to learn of a book do.
    const QJsonObject first_fields = mine_from(view).value("fields").toObject();
    QCOMPARE(first_fields.value("MiscInfo").toString(), QString());
    QQuickItem* host = card->parentItem();
    QVERIFY(host != nullptr && host->setProperty("documentTitle", QStringLiteral("しろくま")));
    QCOMPARE(first_fields.value("Expression").toString(), QStringLiteral("空"));
    const QString first_sentence = first_fields.value("Sentence").toString();
    QVERIFY2(first_sentence.contains(QStringLiteral("<b>空</b>")), qPrintable(first_sentence));
    QVERIFY(first_fields.value("Definition").toString().contains(QStringLiteral("sky")));
    QTRY_COMPARE_WITH_TIMEOUT(toast->property("displayedStatus").toString(),
                              QStringLiteral("added"), 5000);

    // The card settles from its entrance before its frame is read.
    QTRY_VERIFY(!card->property("animating").toBool());
    const QRectF frame = scene_rect_of(card);
    QVERIFY(click_word(view, QStringLiteral("座")));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("座"), 10000);
    QCOMPARE(stack().size(), qsizetype(1));
    QCOMPARE(stack().first(), card);
    QCOMPARE(card_model->property("backCount").toInt(), 1);
    QCOMPARE(card_model->property("forwardCount").toInt(), 0);
    QCOMPARE(scene_rect_of(card), frame);

    anki_.responses["addNote"] = {{"error", "Card failed"}};
    const QJsonObject nested_fields = mine_from(view).value("fields").toObject();
    QCOMPARE(nested_fields.value("Expression").toString(), QStringLiteral("座"));
    QCOMPARE(nested_fields.value("MiscInfo").toString(), QStringLiteral("しろくま"));
    const QString nested_sentence = nested_fields.value("Sentence").toString();
    QVERIFY2(nested_sentence.contains(QStringLiteral("<b>座</b>")), qPrintable(nested_sentence));
    QVERIFY(nested_sentence != first_sentence);
    QVERIFY(nested_fields.value("Definition").toString().contains(QStringLiteral("seat")));
    QTRY_COMPARE_WITH_TIMEOUT(toast->property("displayedStatus").toString(),
                              QStringLiteral("failed"), 5000);

    // Back at the root step, a mine carries the root's entry and sentence.
    click_scene(scene_rect_of(find_named(card, QStringLiteral("lookupBackButton"))).center());
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("空"), 10000);
    const QJsonObject again_fields = mine_from(view).value("fields").toObject();
    QCOMPARE(again_fields.value("Expression").toString(), QStringLiteral("空"));
    QCOMPARE(again_fields.value("Sentence").toString(), first_sentence);

    // The page's own selection replaces the card and its history. The
    // selected word is another one: selecting the same word again toggles the
    // selection off, as in selection.js, and opens nothing.
    QVERIFY(click_word(results_, QStringLiteral("座")));
    QTRY_COMPARE_WITH_TIMEOUT(popup_model_of(stack().first())->property("matchedText").toString(),
                              QStringLiteral("座"), 10000);
    QCOMPARE(stack().size(), qsizetype(1));
    QCOMPARE(popup_model_of(stack().first())->property("backCount").toInt(), 0);
    QCOMPARE(popup_model_of(stack().first())->property("forwardCount").toInt(), 0);
    QCOMPARE(model_->property("html").toString(), results_html);
}

// A mine that finishes while another step is shown marks the entry of the step
// it was started from, so its note button shows once that step returns, by
// Back or by Forward, exactly once, and opens that step's note. The shown
// step's entry stays as it was.
void DictionaryNestedLookupTest::a_late_note_button_returns_with_its_step() {
    QVERIFY(open_page(true));
    anki_.responses["findNotes"] = {{"result", QJsonArray{}}};
    QVERIFY(search(QStringLiteral("星")));
    QVERIFY(click_word(results_, QStringLiteral("空")));
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(1), 10000);
    QQuickItem* card = stack().first();
    QQuickItem* view = web_view_in(card);
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("空"), 10000);
    QVERIFY(click_word(view, QStringLiteral("座")));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("座"), 10000);
    QQuickItem* back = find_named(card, QStringLiteral("lookupBackButton"));
    QQuickItem* forward = find_named(card, QStringLiteral("lookupForwardButton"));
    QTRY_VERIFY(shown(back));

    // The nested step's mine is held while the card goes back to the root.
    anki_.requests.clear();
    anki_.deferred_action = QStringLiteral("addNote");
    QVERIFY(click_slot(view, QStringLiteral("mine")));
    QTRY_VERIFY_WITH_TIMEOUT(anki_.actions().contains(QStringLiteral("addNote")), 10000);
    click_scene(scene_rect_of(back).center());
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("空"), 10000);
    anki_.responses["addNote"] = {{"result", 5151}};
    anki_.release_response();
    QQuickItem* toast = find_named(window_->contentItem(), QStringLiteral("miningToast"));
    QVERIFY(toast != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(toast->property("displayedStatus").toString(),
                              QStringLiteral("added"), 10000);
    QCOMPARE(page_value(view, QStringLiteral("true")), QStringLiteral("true"));
    QCOMPARE(note_buttons(view), QString());

    click_scene(scene_rect_of(forward).center());
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("座"), 10000);
    QTRY_COMPARE_WITH_TIMEOUT(note_buttons(view), QStringLiteral("5151"), 5000);
    anki_.requests.clear();
    QVERIFY(click_slot(view, QStringLiteral("viewNote")));
    QTRY_VERIFY_WITH_TIMEOUT(anki_.actions().contains(QStringLiteral("guiBrowse")), 5000);
    QVERIFY2(anki_.params(QStringLiteral("guiBrowse"))
                 .value(QStringLiteral("query"))
                 .toString()
                 .contains(QStringLiteral("5151")),
             qPrintable(QJsonDocument(anki_.params(QStringLiteral("guiBrowse"))).toJson()));

    // The root step's mine is held while the card goes forward; Back shows it.
    click_scene(scene_rect_of(back).center());
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("空"), 10000);
    QCOMPARE(note_buttons(view), QString());
    anki_.requests.clear();
    QVERIFY(click_slot(view, QStringLiteral("mine")));
    QTRY_VERIFY_WITH_TIMEOUT(anki_.actions().contains(QStringLiteral("addNote")), 10000);
    click_scene(scene_rect_of(forward).center());
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("座"), 10000);
    QTRY_COMPARE_WITH_TIMEOUT(toast->property("displayedStatus").toString(),
                              QStringLiteral("pending"), 10000);
    anki_.responses["addNote"] = {{"result", 6262}};
    anki_.release_response();
    anki_.deferred_action.clear();
    QTRY_COMPARE_WITH_TIMEOUT(toast->property("displayedStatus").toString(),
                              QStringLiteral("added"), 10000);
    QCOMPARE(page_value(view, QStringLiteral("true")), QStringLiteral("true"));
    QCOMPARE(note_buttons(view), QStringLiteral("5151"));
    click_scene(scene_rect_of(back).center());
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("空"), 10000);
    QTRY_COMPARE_WITH_TIMEOUT(note_buttons(view), QStringLiteral("6262"), 5000);

    // Moving again keeps one button per step.
    click_scene(scene_rect_of(forward).center());
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("座"), 10000);
    QCOMPARE(note_buttons(view), QStringLiteral("5151"));
    click_scene(scene_rect_of(back).center());
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("空"), 10000);
    QCOMPARE(note_buttons(view), QStringLiteral("6262"));
}

// Results already on screen take the new colours without another search.
void DictionaryNestedLookupTest::open_results_follow_a_theme_change() {
    QVERIFY(open_page(false));
    QVERIFY(search(QStringLiteral("星")));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(results_), QStringLiteral("星"), 10000);
    // The page's colours, over the background the view paints for it.
    const auto colors = [&] {
        return page_value(results_,
                          QStringLiteral("getComputedStyle(document.body)"
                                         ".getPropertyValue('--background-color').trim()")) +
            results_->property("backgroundColor").value<QColor>().name();
    };
    const auto expected = [&] {
        const QString background = model_->property("background").value<QColor>().name();
        return background + background;
    };
    const QString before = expected();
    QCOMPARE(colors(), before);

    niratan::viewmodels::SettingsViewModel settings;
    settings.setInterfaceColorSource(QStringLiteral("Custom"));
    const QString tinted = expected();
    QVERIFY(tinted != before);
    QTRY_COMPARE_WITH_TIMEOUT(colors(), tinted, 10000);
    settings.setInterfaceColorSource(QStringLiteral("Off"));
    QTRY_COMPARE_WITH_TIMEOUT(colors(), before, 10000);
    QCOMPARE(shown_expression(results_), QStringLiteral("星"));
}

void DictionaryNestedLookupTest::press(Qt::Key key, const QString& text) {
    QTest::sendKeyEvent(QTest::Click, window_, key, text, Qt::NoModifier);
}

QPointF DictionaryNestedLookupTest::element_point(QQuickItem* view, const QString& selector) {
    QJsonArray point;
    const QString script =
        QStringLiteral("(() => { const box = document.querySelector('%1')?.getClientRects()[0];"
                       " return box ? JSON.stringify([box.x + box.width / 2,"
                       " box.y + box.height / 2]) : ''; })()")
            .arg(selector);
    if (!QTest::qWaitFor(
            [&] {
                point = QJsonDocument::fromJson(page_value(view, script).toUtf8()).array();
                return point.size() == 2;
            },
            10000)) {
        return {};
    }
    return view->mapToScene(QPointF(point.at(0).toDouble(), point.at(1).toDouble()));
}

QStringList DictionaryNestedLookupTest::menu_items() const {
    QStringList texts;
    for (QQuickItem* item : niratan::test::visual_items(window_->contentItem())) {
        if (item->inherits("QQuickMenuItem") && shown(item)) {
            texts.append(item->property("text").toString());
        }
    }
    return texts;
}

// After a search the keyboard stays in the field with the word selected, so
// typing the next one replaces it; a word without entries says so; an emptied
// field brings the search history back, but not while an input method is still
// composing the next word.
void DictionaryNestedLookupTest::the_next_word_replaces_the_searched_one() {
    QVERIFY(open_page(false));
    QQuickItem* field = find_named(window_->contentItem(), QStringLiteral("field"));
    QQuickItem* empty = find_named(window_->contentItem(), QStringLiteral("noResults"));
    QQuickItem* history = find_named(window_->contentItem(), QStringLiteral("searchHistory"));
    QVERIFY(field != nullptr && history != nullptr);
    QVERIFY(search(QStringLiteral("星")));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(results_), QStringLiteral("星"), 10000);
    QVERIFY(field->hasActiveFocus());

    QInputMethodEvent composing(QStringLiteral("そ"), {});
    QCoreApplication::sendEvent(field, &composing);
    QVERIFY(model_->property("hasResults").toBool());
    QInputMethodEvent committed;
    committed.setCommitString(QStringLiteral("空"));
    QCoreApplication::sendEvent(field, &committed);
    QCOMPARE(field->property("text").toString(), QStringLiteral("空"));
    press(Qt::Key_Return, QStringLiteral("\r"));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(results_), QStringLiteral("空"), 10000);

    press(Qt::Key_Z, QStringLiteral("z"));
    QCOMPARE(field->property("text").toString(), QStringLiteral("z"));
    press(Qt::Key_Return, QStringLiteral("\r"));
    QVERIFY(empty != nullptr);
    QTRY_VERIFY(shown(empty));
    QVERIFY(niratan::test::visible_texts(empty).join(QLatin1Char(' ')).contains("“z”"));
    press(Qt::Key_X, QStringLiteral("x"));
    QCOMPARE(field->property("text").toString(), QStringLiteral("x"));
    QVERIFY(!history->isVisible());

    QQuickItem* clear = find_named(window_->contentItem(), QStringLiteral("clearButton"));
    QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier,
                      scene_rect_of(clear).center().toPoint());
    QTRY_VERIFY(history->isVisible());
    QVERIFY(!empty->isVisible());
    QVERIFY(field->hasActiveFocus());
}

void DictionaryNestedLookupTest::a_results_word_is_marked_until_escape_closes_the_card() {
    QVERIFY(open_page(true));
    QVERIFY(search(QStringLiteral("星")));
    const auto marked = [this] {
        return page_value(results_,
                          QStringLiteral("[...(CSS.highlights.get('hoshi-selection') ?? [])]"
                                         ".map(range => range.toString()).join('|')"));
    };
    QVERIFY(click_word(results_, QStringLiteral("空")));
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(1), 10000);
    QTRY_COMPARE(marked(), QStringLiteral("空"));

    // The card's document takes the keyboard with a click.
    QQuickItem* card = stack().first();
    QTRY_VERIFY(!card->property("animating").toBool());
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(web_view_in(card)), QStringLiteral("空"), 10000);
    click_scene(card->mapToScene(QPointF(card->width() / 2, card->height() - 12)));
    QTRY_VERIFY(card->isAncestorOf(window_->activeFocusItem()));
    press(Qt::Key_Escape, QStringLiteral("\x1b"));
    QTRY_VERIFY2(stack().isEmpty(), "Escape left the card open");
    QTRY_COMPARE(marked(), QString());
    QVERIFY(model_->property("hasResults").toBool());
    // The results take the keyboard back, for scrolling on.
    QTRY_VERIFY(results_->hasActiveFocus());
}

// The sheet of words to learn shows the same card. Escape closes the card first
// and the sheet next, also from inside the card's document.
void DictionaryNestedLookupTest::escape_closes_the_card_over_the_words_sheet() {
    QVERIFY(open_page(false));
    QQmlComponent component(engine_.get());
    component.setData("import QtQuick\nimport QtQuick.Controls\nimport Niratan\n"
                      "Item { property alias sheet: sheet\n"
                      "JitenWordsPanel { id: sheet; parent: Overlay.overlay } }",
                      QUrl());
    std::unique_ptr<QObject> object(component.beginCreate(engine_->rootContext()));
    auto* holder = qobject_cast<QQuickItem*>(object.get());
    QVERIFY2(holder != nullptr, qPrintable(component.errorString()));
    holder->setParentItem(window_->contentItem());
    component.completeCreate();
    auto* sheet = holder->property("sheet").value<QObject*>();
    QVERIFY(sheet != nullptr && QMetaObject::invokeMethod(sheet, "open"));
    QTRY_VERIFY(sheet->property("opened").toBool());

    QQuickItem* host = nullptr;
    for (QQuickItem* item : niratan::test::visual_items(window_->contentItem())) {
        if (item->property("cardObjectName").toString() == QLatin1String("wordsLookupCard")) {
            host = item;
        }
    }
    QVERIFY(host != nullptr);
    // Closed before its entries are drawn, the card goes without an exit.
    QVERIFY(QMetaObject::invokeMethod(host, "lookup", Q_ARG(QString, QStringLiteral("座")),
                                      Q_ARG(QString, QStringLiteral("座")),
                                      Q_ARG(QRectF, QRectF(40, 40, 20, 20))));
    QVERIFY(host->property("kept").toBool());
    QVERIFY(QMetaObject::invokeMethod(host, "close"));
    QTRY_VERIFY(!host->property("kept").toBool());

    QVERIFY(QMetaObject::invokeMethod(host, "lookup", Q_ARG(QString, QStringLiteral("空")),
                                      Q_ARG(QString, QStringLiteral("空")),
                                      Q_ARG(QRectF, QRectF(40, 40, 20, 20))));
    QQuickItem* card = nullptr;
    QTRY_VERIFY((card = find_named(window_->contentItem(), QStringLiteral("wordsLookupCard"))) &&
                card->isVisible() && !card->property("animating").toBool());
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(web_view_in(card)), QStringLiteral("空"), 10000);
    click_scene(card->mapToScene(QPointF(card->width() / 2, card->height() - 12)));
    QTRY_VERIFY(card->isAncestorOf(window_->activeFocusItem()));

    press(Qt::Key_Escape, QStringLiteral("\x1b"));
    QTRY_VERIFY2(!host->property("open").toBool(), "Escape left the card open");
    QVERIFY(sheet->property("opened").toBool());
    press(Qt::Key_Escape, QStringLiteral("\x1b"));
    QTRY_VERIFY(!sheet->property("opened").toBool());
}

// The web view's own menu stays away while the speaker's opens, and a word that
// cannot be played says so in the card for a moment.
void DictionaryNestedLookupTest::the_card_shows_its_own_menu_and_audio_error() {
    QVERIFY(open_page(true));
    QVERIFY(search(QStringLiteral("星")));
    QVERIFY(click_word(results_, QStringLiteral("空")));
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(1), 10000);
    QQuickItem* card = stack().first();
    QQuickItem* view = web_view_in(card);
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("空"), 10000);
    QTRY_VERIFY(!card->property("animating").toBool());

    const QPointF blank = card->mapToScene(QPointF(card->width() / 2, card->height() - 12));
    QTest::mouseClick(window_, Qt::RightButton, Qt::NoModifier, blank.toPoint());
    QTest::qWait(500);
    QCOMPARE(menu_items(), QStringList());
    const QPointF speaker =
        element_point(view, QStringLiteral(".button-slot[data-kind=\"audio\"]"));
    QVERIFY(!speaker.isNull());
    QTest::mouseClick(window_, Qt::RightButton, Qt::NoModifier, speaker.toPoint());
    QTRY_VERIFY(!menu_items().isEmpty());
    press(Qt::Key_Escape, QStringLiteral("\x1b"));
    QTRY_VERIFY(menu_items().isEmpty());
    QCOMPARE(stack().size(), qsizetype(1));

    QVERIFY(QMetaObject::invokeMethod(popup_model_of(card), "playWordAudio",
                                      Q_ARG(QString, QStringLiteral("file:///nothing"))));
    const auto says_so = [&] {
        return niratan::test::visible_texts(card).contains(
            QStringLiteral("Could not play word audio"));
    };
    QTRY_VERIFY(says_so());
    QTRY_VERIFY_WITH_TIMEOUT(!says_so(), 8000);
}

int main(int argc, char* argv[]) {
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    niratan::test::configure_qml_test_app();

    DictionaryNestedLookupTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_dictionary_nested_lookup.moc"
