// SPDX-License-Identifier: GPL-3.0-or-later
//
// Flow 1, nested: open an EPUB, look up a word, look up a word inside the
// popup and add the card of the child lookup.
//
// The real ReaderPage runs with the real popup documents; the reader's
// textSelected message and a real mouse click inside the popup open the
// popups, and the popup page's own mining script posts each card to a loopback
// AnkiConnect stub. Followed:
//
// - NativeMac/NativeReaderView.swift (handleSelection, popups, popupLayer,
//   closeChildPopups(parent:)) and Features/Popup/PopupPresentationCoordinator
//   .swift (present on top of the stack, closeChildren, dismiss).
// - Features/Popup/PopupView.swift (mineEntry and its document context) and
//   Features/Popup/PopupWebView.swift (Coordinator.didReceive textSelected,
//   userContentController): each popup's mine command reaches the popup that
//   asked, so a child's card carries the child's sentence and entry, never the
//   parent's.
// - Core/AnkiManager.swift (mineAnkiEntry, addNoteAnkiConnect) and Models/
//   Anki.swift (MiningContext).

#include "views/dictionary/audio_scheme_handler.h"
#include "views/reader/reader_scheme_handler.h"
#include "viewmodels/anki/anki_settings_view_model.h"
#include "viewmodels/reader/reader_view_model.h"

#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTest>
#include <QUrl>
#include <QUrlQuery>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <clocale>
#include <exception>
#include <filesystem>
#include <memory>

#include "anki_stub.h"
#include "data_root.h"
#include "epub_fixture.h"
#include "yomitan_fixture.h"

#include "models/profiles/reader_settings.h"
#include "services/anki/anki_config.h"
#include "services/dictionary/dictionary_store.h"
#include "services/profiles/profile_repository.h"
#include "services/settings/settings_store.h"
#include "services/storage/app_paths.h"

using niratan::test::AnkiStub;
using niratan::viewmodels::AnkiSettingsViewModel;
using niratan::viewmodels::ReaderViewModel;

namespace {

const QString kSentence = QStringLiteral("今日は学校に行きます。");
const QString kWord = QStringLiteral("学校");
const QString kChildWord = QStringLiteral("生徒");

QString revision(const ReaderViewModel& reader) {
    return QUrlQuery(QUrl(reader.chapter_url())).queryItemValue(QStringLiteral("v"));
}

void send(ReaderViewModel& reader, const QString& name, const QJsonObject& data) {
    reader.message(name, QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)));
}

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

QQuickItem* find_named(QQuickItem* root, const QString& name) {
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

bool shown(QQuickItem* item) {
    for (QQuickItem* current = item; current != nullptr; current = current->parentItem()) {
        if (!current->isVisible() || current->opacity() <= 0.0) {
            return false;
        }
    }
    return item != nullptr && item->width() > 0 && item->height() > 0;
}

QQuickItem* web_view_in(QQuickItem* surface) {
    for (QQuickItem* child : surface->childItems()) {
        if (child->inherits("QQuickWebEngineView")) {
            return child;
        }
    }
    return nullptr;
}

}  // namespace

class FlowLookupNestedTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void cleanupTestCase();
    void look_up_a_word_inside_the_popup_and_mine_each_card();

   private:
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
    reader_ = ReaderViewModel::instance(0);
    QVERIFY(install_dictionary(niratan::storage::data_root()));
    QVERIFY(niratan::test::write_epub(niratan::storage::data_root() / "nested.epub", "読書の本",
                                      kSentence.toStdString(), "二章目です。"));
    anki_.responses["version"] = {{"result", 6}};
    anki_.responses["deckNames"] = {{"result", QJsonArray{"Default", "Mining"}}};
    anki_.responses["modelNames"] = {{"result", QJsonArray{"Lapis"}}};
    anki_.model_field_responses["Lapis"] = {
        {"result", QJsonArray{"Expression", "Sentence", "Definition"}}};
}

void FlowLookupNestedTest::cleanupTestCase() {
    object_.reset();
    window_.reset();
    if (reader_ != nullptr) {
        reader_->closeBook();
    }
}

QList<QQuickItem*> FlowLookupNestedTest::stack() const {
    QList<QQuickItem*> found;
    const auto collect = [&](auto&& self, QQuickItem* item) -> void {
        if (item->objectName() == QStringLiteral("readerLookupSurface") && shown(item)) {
            found.append(item);
        }
        for (QQuickItem* child : item->childItems()) {
            self(self, child);
        }
    };
    collect(collect, page_);
    return found;
}

// A callback-free read of a popup document: the page answers through its title.
QString FlowLookupNestedTest::page_value(QQuickItem* surface, const QString& expression) {
    QQuickItem* view = web_view_in(surface);
    if (view == nullptr) {
        return {};
    }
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

// A real click on the first character of `text` in a glossary of the popup.
bool FlowLookupNestedTest::click_popup_word(QQuickItem* surface, const QString& text) {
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
                box = QJsonDocument::fromJson(page_value(surface, script).toUtf8()).array();
                return box.size() == 4;
            },
            10000)) {
        return false;
    }
    const QPointF origin =
        web_view_in(surface)->mapToScene(QPointF(box.at(0).toDouble(), box.at(1).toDouble()));
    const QPointF center(origin.x() + box.at(2).toDouble() / 2,
                         origin.y() + box.at(3).toDouble() / 2);
    QTest::mouseClick(window_.get(), Qt::LeftButton, Qt::NoModifier, center.toPoint());
    QTest::qWait(30);
    return true;
}

// The popup's own mining script posts the card; the stub keeps the addNote.
QJsonObject FlowLookupNestedTest::mine_from(QQuickItem* surface) {
    anki_.requests.clear();
    QQuickItem* view = web_view_in(surface);
    QMetaObject::invokeMethod(view, "runJavaScript",
                              Q_ARG(QString, QStringLiteral("mineEntryAtIndex(0);")));
    if (!QTest::qWaitFor([&] { return anki_.actions().contains(QStringLiteral("addNote")); },
                         10000)) {
        return {};
    }
    return anki_.params(QStringLiteral("addNote")).value(QStringLiteral("note")).toObject();
}

// B1, B2, B12, B14: select in the reader, select inside the popup, see the
// child on top, mine the child's card and then the parent's, close both.
void FlowLookupNestedTest::look_up_a_word_inside_the_popup_and_mine_each_card() {
    const std::filesystem::path data_root = niratan::storage::data_root();

    // Anki settings as the user saves them: deck, note type and mappings.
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

    // The popup action bar gives every popup a Close control; openBook reads it.
    auto reader_settings = niratan::profiles::default_reader_settings();
    reader_settings.popup_action_bar = true;
    auto settings_store = niratan::settings::SettingsStore::create();
    QVERIFY(settings_store);
    QVERIFY(settings_store->save_active_reader(reader_settings) ==
            niratan::settings::StoreError::none);

    const QUrl source =
        QUrl::fromLocalFile(QString::fromStdString((data_root / "nested.epub").string()));
    QVERIFY(reader_->importAndOpen(source));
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
    QQuickItem* parent_popup = stack().first();

    QVERIFY2(click_popup_word(parent_popup, kChildWord),
             "the popup never showed the glossary word");
    QTRY_COMPARE_WITH_TIMEOUT(stack().size(), qsizetype(2), 10000);
    QQuickItem* child_popup = stack().at(1);
    QVERIFY(child_popup->property("child").toBool());
    QVERIFY(parent_popup->isVisible());
    QTRY_COMPARE_WITH_TIMEOUT(
        page_value(child_popup, QStringLiteral("window.lookupEntries?.[0]?.expression")),
        kChildWord, 10000);

    // The child's card: its own entry and its own sentence from the popup's
    // document, never the parent's reader sentence.
    const QJsonObject child_note = mine_from(child_popup);
    QVERIFY2(!child_note.isEmpty(), "the child's mine never reached Anki");
    const QJsonObject child_fields = child_note.value("fields").toObject();
    QCOMPARE(child_fields.value("Expression").toString(), kChildWord);
    QVERIFY(child_fields.value("Sentence")
                .toString()
                .contains(QStringLiteral("<b>") + kChildWord + QStringLiteral("</b>")));
    QVERIFY(!child_fields.value("Sentence").toString().contains(QStringLiteral("今日")));
    QVERIFY(child_fields.value("Definition").toString().contains(QStringLiteral("student")));
    // The page's toast shows the result of the last command from any popup.
    QQuickItem* toast = find_type(page_, QLatin1StringView("AnkiMiningToast"));
    QVERIFY(toast != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(toast->property("displayedStatus").toString(),
                              QStringLiteral("added"), 5000);
    anki_.responses["addNote"] = {{"error", "Card failed"}};

    // The parent's card still carries the reader's sentence and its entry.
    const QJsonObject parent_note = mine_from(parent_popup);
    QVERIFY2(!parent_note.isEmpty(), "the parent's mine never reached Anki");
    const QJsonObject parent_fields = parent_note.value("fields").toObject();
    QCOMPARE(parent_fields.value("Expression").toString(), kWord);
    QCOMPARE(parent_fields.value("Sentence").toString(),
             QStringLiteral("今日は<b>学校</b>に行きます。"));
    QVERIFY(parent_fields.value("Definition").toString().contains(QStringLiteral("school")));
    QTRY_COMPARE_WITH_TIMEOUT(toast->property("displayedStatus").toString(),
                              QStringLiteral("failed"), 5000);

    // Closing the child returns to the parent; closing the parent clears all.
    QQuickItem* child_close = find_named(child_popup, QStringLiteral("lookupCloseButton"));
    QVERIFY(shown(child_close));
    QTest::mouseClick(
        window_.get(), Qt::LeftButton, Qt::NoModifier,
        child_close->mapToScene(QPointF(child_close->width() / 2, child_close->height() / 2))
            .toPoint());
    QTRY_COMPARE(stack().size(), qsizetype(1));
    QQuickItem* parent_close = find_named(parent_popup, QStringLiteral("lookupCloseButton"));
    QVERIFY(shown(parent_close));
    QTest::mouseClick(
        window_.get(), Qt::LeftButton, Qt::NoModifier,
        parent_close->mapToScene(QPointF(parent_close->width() / 2, parent_close->height() / 2))
            .toPoint());
    QTRY_COMPARE(stack().size(), qsizetype(0));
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
    std::setlocale(LC_NUMERIC, "C");
    QGuiApplication::setApplicationName(QStringLiteral("NiratanTest"));
    QGuiApplication::setOrganizationName(QStringLiteral("niratan"));
    QQuickStyle::setStyle(QStringLiteral("NiratanStyle"));
    FlowLookupNestedTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_flow_lookup_nested.moc"
