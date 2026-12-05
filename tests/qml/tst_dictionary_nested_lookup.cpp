// SPDX-License-Identifier: GPL-3.0-or-later
//
// The lookup card over the dictionary page, following Features/Dictionary/
// DictionarySearchView.swift (handleTextSelection, closePopups, runLookup)
// and NativeMac NativeDictionaryPopupView, with the owner decision that
// departs from Features/Popup/PopupPresentationCoordinator.swift (present): a
// selection inside the card looks the text up in the same card as one more
// step of its history, so the page shows at most one card. For the same
// decision the card's action bar follows PopupView.swift's showsActionBar
// (popupActionBar or history) rather than NativeDictionaryPopupView's
// (popupActionBar alone).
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

#include "../dictionary/yomitan_fixture.h"
#include "anki_stub.h"
#include "data_root.h"

#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTest>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <clocale>
#include <filesystem>
#include <memory>

using niratan::test::AnkiStub;

class DictionaryNestedLookupTest : public QObject {
    Q_OBJECT

   private slots:
    void a_results_word_opens_the_card_and_a_card_word_looks_up_in_place();
    void steps_follow_the_chevrons_and_a_middle_selection_drops_forward();
    void selections_without_results();
    void closing_returns_to_the_results_and_a_search_replaces_the_card();
    void a_results_tap_outside_closes_the_card();
    void chevrons_follow_the_action_bar_or_history();
    void a_late_note_button_returns_with_its_step();

   private:
    bool open_page(bool action_bar);
    bool search(const QString& text);
    QList<QQuickItem*> stack() const;
    QQuickItem* find_named(QQuickItem* root, const QString& name) const;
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

QQuickItem* web_view_in(QQuickItem* item) {
    if (item->inherits("QQuickWebEngineView")) {
        return item;
    }
    for (QQuickItem* child : item->childItems()) {
        if (QQuickItem* found = web_view_in(child)) {
            return found;
        }
    }
    return nullptr;
}

QObject* popup_model_of(QQuickItem* surface) {
    return surface->property("popupModel").value<QObject*>();
}

QRectF scene_rect_of(QQuickItem* item) {
    return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
}

bool shown(QQuickItem* item) {
    for (QQuickItem* current = item; current != nullptr; current = current->parentItem()) {
        if (!current->isVisible() || current->opacity() <= 0.0) {
            return false;
        }
    }
    return item != nullptr && item->width() > 0 && item->height() > 0;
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
        {"result", QJsonArray{"Expression", "Sentence", "Definition"}}};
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
                                                {"Definition", "{glossary}"}};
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
    window_->setProperty("sectionIndex", 1);
    QTest::qWait(100);
    results_ = find_named(window_->contentItem(), QStringLiteral("results"));
    model_ = window_->findChild<QObject*>(QStringLiteral("popupModel"));
    return results_ != nullptr && model_ != nullptr;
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
    QList<QQuickItem*> found;
    const auto collect = [&](auto&& self, QQuickItem* item) -> void {
        if (item->objectName() == QStringLiteral("dictionaryLookupSurface") && shown(item)) {
            found.append(item);
        }
        for (QQuickItem* child : item->childItems()) {
            self(self, child);
        }
    };
    collect(collect, window_->contentItem());
    return found;
}

QQuickItem* DictionaryNestedLookupTest::find_named(QQuickItem* root, const QString& name) const {
    if (root->objectName() == name) {
        return root;
    }
    for (QQuickItem* child : root->childItems()) {
        if (QQuickItem* found = find_named(child, name)) {
            return found;
        }
    }
    return nullptr;
}

// A callback-free read of a document: the page answers through its title.
QString DictionaryNestedLookupTest::page_value(QQuickItem* view, const QString& expression) {
    const QString token = QStringLiteral("t%1|").arg(++token_);
    QMetaObject::invokeMethod(
        view, "runJavaScript",
        Q_ARG(QString, QStringLiteral("document.title = '%1' + (%2)").arg(token, expression)));
    QString value;
    const bool answered = QTest::qWaitFor(
        [&] {
            const QString title = view->property("title").toString();
            if (!title.startsWith(token)) {
                return false;
            }
            value = title.mid(token.size());
            return true;
        },
        3000);
    return answered ? value : QString();
}

void DictionaryNestedLookupTest::click_scene(QPointF point) {
    QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, point.toPoint());
    QTest::qWait(30);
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
    const QString quoted =
        QString::fromUtf8(QJsonDocument(QJsonArray{text}).toJson(QJsonDocument::Compact))
            .mid(1)
            .chopped(1);
    const QString script = QStringLiteral(R"JS((function() {
        if (typeof window.webkit?.messageHandlers?.textSelected !== 'object') return '';
        const walker = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT);
        let node;
        while ((node = walker.nextNode())) {
            const at = node.textContent.indexOf(%1);
            if (at < 0 || !node.parentElement.closest('.glossary-content')) continue;
            const range = document.createRange();
            range.setStart(node, at);
            range.setEnd(node, at + 1);
            const box = range.getBoundingClientRect();
            return JSON.stringify([box.x, box.y, box.width, box.height]);
        }
        return '';
    })())JS")
                               .arg(quoted);
    QJsonArray box;
    if (!QTest::qWaitFor(
            [&] {
                box = QJsonDocument::fromJson(page_value(view, script).toUtf8()).array();
                return box.size() == 4;
            },
            10000)) {
        return false;
    }
    const QPointF origin = view->mapToScene(QPointF(box.at(0).toDouble(), box.at(1).toDouble()));
    const QRectF word(origin, QSizeF(box.at(2).toDouble(), box.at(3).toDouble()));
    if (rect != nullptr) {
        *rect = word;
    }
    click_scene(word.center());
    return true;
}

// The popup's own mining script posts the card; the stub keeps the addNote.
QJsonObject DictionaryNestedLookupTest::mine_from(QQuickItem* view) {
    anki_.requests.clear();
    QMetaObject::invokeMethod(view, "runJavaScript",
                              Q_ARG(QString, QStringLiteral("mineEntryAtIndex(0);")));
    if (!QTest::qWaitFor([&] { return anki_.actions().contains(QStringLiteral("addNote")); },
                         10000)) {
        return {};
    }
    return anki_.params(QStringLiteral("addNote")).value(QStringLiteral("note")).toObject();
}

// The expression of the first entry a document shows now.
QString DictionaryNestedLookupTest::shown_expression(QQuickItem* view) {
    return page_value(view, QStringLiteral("String(window.lookupEntries?.[0]?.expression ?? '')"));
}

// B11, B1, B2: a results word opens the card instead of replacing the
// results; a word inside the card is looked up in the same card. B12: each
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
    const QJsonObject first_fields = mine_from(view).value("fields").toObject();
    QCOMPARE(first_fields.value("Expression").toString(), QStringLiteral("空"));
    const QString first_sentence = first_fields.value("Sentence").toString();
    QVERIFY2(first_sentence.contains(QStringLiteral("<b>空</b>")), qPrintable(first_sentence));
    QVERIFY(first_fields.value("Definition").toString().contains(QStringLiteral("sky")));
    QTRY_COMPARE_WITH_TIMEOUT(toast->property("displayedStatus").toString(),
                              QStringLiteral("added"), 5000);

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

// The chevrons move through the steps; a selection at a middle step drops
// the forward steps, as popup.js redirect does.
void DictionaryNestedLookupTest::steps_follow_the_chevrons_and_a_middle_selection_drops_forward() {
    QVERIFY(open_page(true));
    QVERIFY(search(QStringLiteral("星")));
    QVERIFY(click_word(results_, QStringLiteral("空")));
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(1), 10000);
    QQuickItem* card = stack().first();
    QQuickItem* view = web_view_in(card);
    QObject* card_model = popup_model_of(card);
    QVERIFY(click_word(view, QStringLiteral("座")));
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("座"), 10000);

    QQuickItem* back = find_named(card, QStringLiteral("lookupBackButton"));
    QQuickItem* forward = find_named(card, QStringLiteral("lookupForwardButton"));
    QVERIFY(shown(back));
    QCOMPARE(back->opacity(), 1.0);
    QCOMPARE(forward->opacity(), 0.3);
    click_scene(scene_rect_of(back).center());
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("空"), 10000);
    QCOMPARE(card_model->property("forwardCount").toInt(), 1);
    QCOMPARE(page_value(view, QStringLiteral("window.hoshiSelection.selection === null")),
             QStringLiteral("true"));
    click_scene(scene_rect_of(forward).center());
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("座"), 10000);
    QCOMPARE(card_model->property("backCount").toInt(), 1);
    QCOMPARE(card_model->property("forwardCount").toInt(), 0);

    click_scene(scene_rect_of(back).center());
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("空"), 10000);
    QVERIFY(click_word(view, QStringLiteral("空")));
    QTRY_COMPARE_WITH_TIMEOUT(card_model->property("backCount").toInt(), 1, 10000);
    QCOMPARE(card_model->property("forwardCount").toInt(), 0);
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("空"), 10000);
    QCOMPARE(stack().size(), qsizetype(1));
}

// B11: a results selection without entries closes the card and leaves the
// results; a card selection without entries leaves the card as it is.
void DictionaryNestedLookupTest::selections_without_results() {
    QVERIFY(open_page(true));
    QVERIFY(search(QStringLiteral("星")));
    const QString results_html = model_->property("html").toString();
    QVERIFY(click_word(results_, QStringLiteral("空")));
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(1), 10000);
    QQuickItem* view = web_view_in(stack().first());
    QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("空"), 10000);

    // "sky" has no Japanese to look up.
    QVERIFY(click_word(view, QStringLiteral("sky")));
    QTest::qWait(300);
    QCOMPARE(shown_expression(view), QStringLiteral("空"));
    QCOMPARE(popup_model_of(stack().first())->property("backCount").toInt(), 0);
    QCOMPARE(stack().size(), qsizetype(1));

    QVERIFY(click_word(results_, QStringLiteral("未")));
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(0), 10000);
    QCOMPARE(model_->property("html").toString(), results_html);
    QVERIFY(results_->isVisible());
}

// B4, B11: Close returns to the unchanged results from any step; the next
// card starts a new history, and a new search closes the card.
void DictionaryNestedLookupTest::closing_returns_to_the_results_and_a_search_replaces_the_card() {
    QVERIFY(open_page(true));
    QVERIFY(search(QStringLiteral("星")));
    const QString results_html = model_->property("html").toString();
    QVERIFY(click_word(results_, QStringLiteral("空")));
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(1), 10000);
    QQuickItem* card = stack().first();
    QVERIFY(click_word(web_view_in(card), QStringLiteral("座")));
    QTRY_COMPARE_WITH_TIMEOUT(popup_model_of(card)->property("backCount").toInt(), 1, 10000);

    QQuickItem* close = find_named(card, QStringLiteral("lookupCloseButton"));
    QVERIFY(shown(close));
    click_scene(scene_rect_of(close).center());
    QTRY_COMPARE(stack().size(), qsizetype(0));
    QCOMPARE(model_->property("html").toString(), results_html);
    QTRY_COMPARE_WITH_TIMEOUT(
        page_value(results_, QStringLiteral("window.hoshiSelection.selection === null")),
        QStringLiteral("true"), 5000);

    QVERIFY(click_word(results_, QStringLiteral("空")));
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(1), 10000);
    QCOMPARE(popup_model_of(stack().first())->property("backCount").toInt(), 0);
    QVERIFY(search(QStringLiteral("空")));
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(0), 10000);
}

// B3: a tap in the results outside the card closes it from any step.
void DictionaryNestedLookupTest::a_results_tap_outside_closes_the_card() {
    QVERIFY(open_page(true));
    QVERIFY(search(QStringLiteral("星")));
    const QString results_html = model_->property("html").toString();
    QVERIFY(click_word(results_, QStringLiteral("空")));
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(1), 10000);
    QQuickItem* card = stack().first();
    QVERIFY(click_word(web_view_in(card), QStringLiteral("座")));
    QTRY_COMPARE_WITH_TIMEOUT(popup_model_of(card)->property("backCount").toInt(), 1, 10000);

    // The bottom edge of the results is clear of the card.
    const QPointF outside =
        results_->mapToScene(QPointF(results_->width() / 2, results_->height() - 8));
    QVERIFY(!scene_rect_of(card).contains(outside));
    click_scene(outside);
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(0), 10000);
    QCOMPARE(model_->property("html").toString(), results_html);
}

// B5, D8: the card shows its action bar while popupActionBar is on or it has
// history, PopupView.swift's showsActionBar (popupActionBar || backCount > 0
// || forwardCount > 0). This is an owner decision departing from
// NativeDictionaryPopupView, whose bar follows popupActionBar alone, so that
// nested steps can be navigated with default settings. The bar sits above
// the document and never covers it. After Back the forward step keeps the bar
// with Forward active and Back inactive. Close works at every step; with no
// bar at the root, a tap in the results outside the card closes it.
void DictionaryNestedLookupTest::chevrons_follow_the_action_bar_or_history() {
    for (const bool action_bar : {false, true}) {
        QVERIFY(open_page(action_bar));
        QVERIFY(search(QStringLiteral("星")));
        QVERIFY(click_word(results_, QStringLiteral("空")));
        QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(1), 10000);
        QQuickItem* card = stack().first();
        QQuickItem* view = web_view_in(card);
        QObject* model = popup_model_of(card);
        QQuickItem* bar = find_named(card, QStringLiteral("lookupActionBar"));
        QQuickItem* back = find_named(card, QStringLiteral("lookupBackButton"));
        QQuickItem* forward = find_named(card, QStringLiteral("lookupForwardButton"));
        QQuickItem* close = find_named(card, QStringLiteral("lookupCloseButton"));
        QVERIFY(bar != nullptr && back != nullptr && forward != nullptr && close != nullptr);
        QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("空"), 10000);
        QCOMPARE(shown(bar), action_bar);
        QCOMPARE(shown(close), action_bar);

        const auto content_is_clear = [&] {
            const QRectF bar_rect = scene_rect_of(bar);
            const QRectF view_rect = scene_rect_of(view);
            const QRectF card_rect = scene_rect_of(card);
            return view_rect.top() >= bar_rect.bottom() && view_rect.height() > 0 &&
                view_rect.bottom() <= card_rect.bottom();
        };

        QVERIFY(click_word(view, QStringLiteral("座")));
        QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("座"), 10000);
        QCOMPARE(model->property("backCount").toInt(), 1);
        QTRY_VERIFY(shown(bar));
        QVERIFY(shown(back));
        QCOMPARE(back->opacity(), 1.0);
        QCOMPARE(forward->opacity(), 0.3);
        QTRY_VERIFY(content_is_clear());

        click_scene(scene_rect_of(back).center());
        QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("空"), 10000);
        QCOMPARE(model->property("backCount").toInt(), 0);
        QCOMPARE(model->property("forwardCount").toInt(), 1);
        QCOMPARE(page_value(view, QStringLiteral("backStack.length + ',' + forwardStack.length")),
                 QStringLiteral("0,1"));
        QVERIFY(shown(bar));
        QCOMPARE(back->opacity(), 0.3);
        QCOMPARE(forward->opacity(), 1.0);
        QVERIFY(content_is_clear());

        click_scene(scene_rect_of(forward).center());
        QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("座"), 10000);
        QCOMPARE(model->property("backCount").toInt(), 1);
        QCOMPARE(model->property("forwardCount").toInt(), 0);

        // Close at the nested step, then at the root step with a forward step.
        QVERIFY(shown(close));
        click_scene(scene_rect_of(close).center());
        QTRY_COMPARE(stack().size(), qsizetype(0));
        QVERIFY(click_word(results_, QStringLiteral("空")));
        QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(1), 10000);
        card = stack().first();
        view = web_view_in(card);
        QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("空"), 10000);
        QVERIFY(click_word(view, QStringLiteral("座")));
        QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("座"), 10000);
        back = find_named(card, QStringLiteral("lookupBackButton"));
        QTRY_VERIFY(shown(back));
        click_scene(scene_rect_of(back).center());
        QTRY_COMPARE_WITH_TIMEOUT(shown_expression(view), QStringLiteral("空"), 10000);
        close = find_named(card, QStringLiteral("lookupCloseButton"));
        QVERIFY(shown(close));
        click_scene(scene_rect_of(close).center());
        QTRY_COMPARE(stack().size(), qsizetype(0));

        // A fresh card at the root step: Close when the bar shows, otherwise a
        // tap in the results outside the card.
        QVERIFY(click_word(results_, QStringLiteral("空")));
        QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(1), 10000);
        card = stack().first();
        QTRY_COMPARE_WITH_TIMEOUT(shown_expression(web_view_in(card)), QStringLiteral("空"), 10000);
        QCOMPARE(shown(find_named(card, QStringLiteral("lookupActionBar"))), action_bar);
        if (action_bar) {
            click_scene(
                scene_rect_of(find_named(card, QStringLiteral("lookupCloseButton"))).center());
        } else {
            const QPointF outside =
                results_->mapToScene(QPointF(results_->width() / 2, results_->height() - 8));
            QVERIFY(!scene_rect_of(card).contains(outside));
            click_scene(outside);
        }
        QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(0), 10000);
    }
}

// An owner decision beyond Swift, where every step is a popup of its own: a
// mine that finishes while another step is shown marks the entry of the step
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
    QTest::qWait(300);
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
    anki_.responses["addNote"] = {{"result", 6262}};
    anki_.release_response();
    anki_.deferred_action.clear();
    QTest::qWait(500);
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

int main(int argc, char* argv[]) {
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    QGuiApplication::setApplicationName(QStringLiteral("NiratanTest"));
    QGuiApplication::setOrganizationName(QStringLiteral("niratan"));
    QQuickStyle::setStyle(QStringLiteral("NiratanStyle"));

    DictionaryNestedLookupTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_dictionary_nested_lookup.moc"
