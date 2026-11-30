// SPDX-License-Identifier: GPL-3.0-or-later
//
// Nested popups over the dictionary page, following Features/Dictionary/
// DictionarySearchView.swift (popups, nestedPopups(geometry:),
// handleTextSelection, closePopups, closeChildPopups(parent:), runLookup),
// Features/Popup/PopupPresentationCoordinator.swift (present, closeChildren,
// dismiss) and NativeMac NativeDictionaryPopupView (actionBar, which shows
// only while popupActionBar is on).
//
// The real MainWindow shows the Dictionary section. A search fills the results
// document (objectName results); real mouse events click a word inside it and
// then inside the popups it opens. The popups are dictionaryLookupSurface
// items; a child reports child == true. Each popup's action bar holds
// lookupBackButton, lookupForwardButton and lookupCloseButton.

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
    void a_results_word_opens_the_first_popup_and_popups_stack();
    void a_selection_without_results_closes_the_popups();
    void closing_returns_to_the_results_and_a_search_replaces_the_stack();
    void a_results_tap_outside_closes_the_stack();
    void chevrons_show_only_with_the_action_bar();

   private:
    bool open_page(bool action_bar);
    bool search(const QString& text);
    QList<QQuickItem*> stack() const;
    QQuickItem* find_named(QQuickItem* root, const QString& name) const;
    QString page_value(QQuickItem* view, const QString& expression);
    bool click_word(QQuickItem* view, const QString& text, QRectF* rect = nullptr);
    void click_scene(QPointF point);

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

// B11, B1, B2, B3: a results word opens the first popup instead of replacing
// the results; a popup word opens a child on top of it.
void DictionaryNestedLookupTest::a_results_word_opens_the_first_popup_and_popups_stack() {
    QVERIFY(open_page(true));
    QVERIFY(search(QStringLiteral("星")));
    const QString results_html = model_->property("html").toString();
    QVERIFY(stack().isEmpty());

    QVERIFY2(click_word(results_, QStringLiteral("空")), "the results never showed the word");
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(1), 10000);
    QQuickItem* first = stack().first();
    QVERIFY(!first->property("child").toBool());
    QCOMPARE(popup_model_of(first)->property("matchedText").toString(), QStringLiteral("空"));
    QCOMPARE(model_->property("html").toString(), results_html);
    QVERIFY(results_->isVisible());

    QRectF word;
    QVERIFY(click_word(web_view_in(first), QStringLiteral("座"), &word));
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(2), 10000);
    QQuickItem* child = stack().at(1);
    QVERIFY(child->property("child").toBool());
    QVERIFY(first->isVisible());
    QCOMPARE(popup_model_of(child)->property("matchedText").toString(), QStringLiteral("座"));
    const QRectF anchor = child->property("selectionAnchor").toRectF();
    // The anchor is in the popup's parent (the page) coordinates.
    const QPointF page_origin = first->parentItem()->mapToScene(QPointF());
    QVERIFY2(qAbs(anchor.x() - (word.x() - page_origin.x())) < 3 &&
                 qAbs(anchor.y() - (word.y() - page_origin.y())) < 3 && anchor.width() > 0,
             qPrintable(QStringLiteral("anchor %1,%2 for word %3,%4")
                            .arg(anchor.x())
                            .arg(anchor.y())
                            .arg(word.x())
                            .arg(word.y())));
    const QRectF frame = scene_rect_of(child);
    QVERIFY(frame.left() >= 0 && frame.top() >= 0 && frame.right() <= window_->width() &&
            frame.bottom() <= window_->height());

    // B12: each popup mines its own entry and sentence; the toast shows the
    // result of the last command from any popup.
    QQuickItem* toast = find_named(window_->contentItem(), QStringLiteral("miningToast"));
    QVERIFY(toast != nullptr);
    const QJsonObject first_fields = mine_from(web_view_in(first)).value("fields").toObject();
    QCOMPARE(first_fields.value("Expression").toString(), QStringLiteral("空"));
    const QString first_sentence = first_fields.value("Sentence").toString();
    QVERIFY2(first_sentence.contains(QStringLiteral("<b>空</b>")), qPrintable(first_sentence));
    QVERIFY(first_fields.value("Definition").toString().contains(QStringLiteral("sky")));
    QTRY_COMPARE_WITH_TIMEOUT(toast->property("displayedStatus").toString(),
                              QStringLiteral("added"), 5000);

    anki_.responses["addNote"] = {{"error", "Card failed"}};
    const QJsonObject child_fields = mine_from(web_view_in(child)).value("fields").toObject();
    QCOMPARE(child_fields.value("Expression").toString(), QStringLiteral("座"));
    const QString child_sentence = child_fields.value("Sentence").toString();
    QVERIFY2(child_sentence.contains(QStringLiteral("<b>座</b>")), qPrintable(child_sentence));
    QVERIFY(child_sentence != first_sentence);
    QVERIFY(child_fields.value("Definition").toString().contains(QStringLiteral("seat")));
    QTRY_COMPARE_WITH_TIMEOUT(toast->property("displayedStatus").toString(),
                              QStringLiteral("failed"), 5000);

    // The page's own selection closes every popup and opens the first one. The
    // selected word is another one: selecting the same word again toggles the
    // selection off, as in selection.js, and opens nothing.
    QVERIFY(click_word(results_, QStringLiteral("座")));
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(1), 10000);
    QVERIFY(!stack().first()->property("child").toBool());
    QCOMPARE(model_->property("html").toString(), results_html);
}

// B11: a selection without results closes the popups and leaves the results.
void DictionaryNestedLookupTest::a_selection_without_results_closes_the_popups() {
    QVERIFY(open_page(true));
    QVERIFY(search(QStringLiteral("星")));
    const QString results_html = model_->property("html").toString();
    QVERIFY(click_word(results_, QStringLiteral("空")));
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(1), 10000);

    QVERIFY(click_word(results_, QStringLiteral("未")));
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(0), 10000);
    QCOMPARE(model_->property("html").toString(), results_html);
    QVERIFY(results_->isVisible());
}

// B4, B11: closing the last popup returns to the unchanged results; a new
// search replaces the whole stack.
void DictionaryNestedLookupTest::closing_returns_to_the_results_and_a_search_replaces_the_stack() {
    QVERIFY(open_page(true));
    QVERIFY(search(QStringLiteral("星")));
    const QString results_html = model_->property("html").toString();
    QVERIFY(click_word(results_, QStringLiteral("空")));
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(1), 10000);
    QQuickItem* first_view = web_view_in(stack().first());
    QVERIFY(click_word(first_view, QStringLiteral("座")));
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(2), 10000);
    QCOMPARE(page_value(first_view, QStringLiteral("window.hoshiSelection.selection !== null")),
             QStringLiteral("true"));

    QQuickItem* child_close = find_named(stack().at(1), QStringLiteral("lookupCloseButton"));
    QVERIFY(shown(child_close));
    click_scene(scene_rect_of(child_close).center());
    QTRY_COMPARE(stack().size(), qsizetype(1));
    QTRY_COMPARE_WITH_TIMEOUT(
        page_value(first_view, QStringLiteral("window.hoshiSelection.selection === null")),
        QStringLiteral("true"), 5000);
    QQuickItem* first_close = find_named(stack().first(), QStringLiteral("lookupCloseButton"));
    QVERIFY(shown(first_close));
    click_scene(scene_rect_of(first_close).center());
    QTRY_COMPARE(stack().size(), qsizetype(0));
    QCOMPARE(model_->property("html").toString(), results_html);

    QVERIFY(click_word(results_, QStringLiteral("空")));
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(1), 10000);
    QVERIFY(search(QStringLiteral("空")));
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(0), 10000);
}

// B3: a tap outside every popup closes the stack and leaves the results.
void DictionaryNestedLookupTest::a_results_tap_outside_closes_the_stack() {
    QVERIFY(open_page(true));
    QVERIFY(search(QStringLiteral("星")));
    const QString results_html = model_->property("html").toString();
    QVERIFY(click_word(results_, QStringLiteral("空")));
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(1), 10000);
    QQuickItem* first = stack().first();
    QVERIFY(click_word(web_view_in(first), QStringLiteral("座")));
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(2), 10000);

    // The bottom edge of the results is clear of both popups.
    const QPointF outside =
        results_->mapToScene(QPointF(results_->width() / 2, results_->height() - 8));
    for (QQuickItem* popup : stack()) {
        QVERIFY(!scene_rect_of(popup).contains(outside));
    }
    click_scene(outside);
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(0), 10000);
    QCOMPARE(model_->property("html").toString(), results_html);
}

// B5, D8: NativeDictionaryPopupView shows its action bar only while
// popupActionBar is on; history does not force it.
void DictionaryNestedLookupTest::chevrons_show_only_with_the_action_bar() {
    for (const bool action_bar : {false, true}) {
        QVERIFY(open_page(action_bar));
        QVERIFY(search(QStringLiteral("星")));
        QVERIFY(click_word(results_, QStringLiteral("空")));
        QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(1), 10000);
        QQuickItem* first = stack().first();
        QQuickItem* view = web_view_in(first);
        QObject* model = popup_model_of(first);
        QTRY_COMPARE_WITH_TIMEOUT(
            page_value(view,
                       QStringLiteral("typeof window.webkit?.messageHandlers?.lookupRedirect")),
            QStringLiteral("object"), 10000);
        page_value(view,
                   QStringLiteral("(window.webkit.messageHandlers.lookupRedirect"
                                  ".postMessage('座').then(count => { if (count > 0) "
                                  "redirect(count); }), 'sent')"));
        QTRY_COMPARE_WITH_TIMEOUT(model->property("backCount").toInt(), 1, 10000);
        QQuickItem* back = find_named(first, QStringLiteral("lookupBackButton"));
        QQuickItem* forward = find_named(first, QStringLiteral("lookupForwardButton"));
        QCOMPARE(shown(find_named(first, QStringLiteral("lookupActionBar"))), action_bar);
        QCOMPARE(shown(back), action_bar);
        if (!action_bar) {
            continue;
        }
        QCOMPARE(back->opacity(), 1.0);
        QCOMPARE(forward->opacity(), 0.3);
        click_scene(scene_rect_of(back).center());
        QTRY_COMPARE(model->property("forwardCount").toInt(), 1);
        QCOMPARE(page_value(view, QStringLiteral("backStack.length + ',' + forwardStack.length")),
                 QStringLiteral("0,1"));
    }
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
