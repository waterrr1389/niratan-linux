// SPDX-License-Identifier: GPL-3.0-or-later
//
// Flow 3, search history: the dictionary page in the real MainWindow, driven
// with real keys and clicks. Follows Hoshi Reader d7bdfdc
// Features/Dictionary/DictionarySearchView.swift (runLookup,
// addToSearchHistory, the overlay shown while lastQuery is empty, onSelect,
// onClear, SearchHistoryView) and 185bcf5 (onDelete), with the task's desktop
// removal (a visible Remove control and a context menu). The data root is a
// temporary directory holding a Probe dictionary that answers "decide" and
// "school".

#include "../viewmodels/data_root.h"

#include "services/dictionary/dictionary_store.h"
#include "services/dictionary/search_history.h"
#include "services/profiles/profile_repository.h"
#include "services/storage/app_paths.h"
#include "views/dictionary/audio_scheme_handler.h"
#include "views/reader/reader_scheme_handler.h"
#include "yomitan_fixture.h"

#include <QAccessible>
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
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <clocale>
#include <filesystem>
#include <memory>

namespace {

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

bool shown(QQuickItem* item) {
    return item != nullptr && item->isVisible() && item->opacity() > 0 && item->width() > 0 &&
        item->height() > 0;
}

QQuickItem* named(QQuickItem* item, const QString& name) {
    if (item->objectName() == name) {
        return item;
    }
    for (auto* child : item->childItems()) {
        if (auto* found = named(child, name)) {
            return found;
        }
    }
    return nullptr;
}

void collect_texts(QQuickItem* item, QStringList& texts) {
    if (!item->isVisible()) {
        return;
    }
    const QVariant text = item->property("text");
    if (text.isValid() && !text.toString().isEmpty()) {
        texts.append(text.toString());
    }
    for (auto* child : item->childItems()) {
        collect_texts(child, texts);
    }
}

QStringList texts(QQuickItem* item) {
    QStringList result;
    if (item) {
        collect_texts(item, result);
    }
    return result;
}

// Every visible item named `name`, in tree order.
void collect_shown(QQuickItem* item, const QString& name, QList<QQuickItem*>& found) {
    if (!item->isVisible()) {
        return;
    }
    if (item->objectName() == name) {
        found.append(item);
    }
    for (auto* child : item->childItems()) {
        collect_shown(child, name, found);
    }
}

QList<QQuickItem*> shown_named(QQuickItem* root, const QString& name) {
    QList<QQuickItem*> found;
    collect_shown(root, name, found);
    return found;
}

QQuickItem* row_for(QQuickItem* root, const QString& term) {
    for (auto* row : shown_named(root, QStringLiteral("searchHistoryRow"))) {
        if (texts(row).contains(term)) {
            return row;
        }
    }
    return nullptr;
}

QStringList row_terms(QQuickItem* root) {
    QStringList terms;
    for (auto* row : shown_named(root, QStringLiteral("searchHistoryRow"))) {
        for (const QString& text : texts(row)) {
            if (text == QStringLiteral("decide") || text == QStringLiteral("school")) {
                terms.append(text);
            }
        }
    }
    return terms;
}

QPoint center(QQuickItem* item) {
    return item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint();
}

QStringList stored_terms() {
    QFile file(QString::fromStdString(
        niratan::dictionary::search_history_path(niratan::storage::data_root()).string()));
    QStringList terms;
    if (!file.open(QIODevice::ReadOnly)) {
        return terms;
    }
    for (const QJsonValue& value : QJsonDocument::fromJson(file.readAll()).array()) {
        terms.append(value.toObject().value("term").toString());
    }
    return terms;
}

QByteArray stored_bytes() {
    QFile file(QString::fromStdString(
        niratan::dictionary::search_history_path(niratan::storage::data_root()).string()));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

double stored_first_date() {
    QFile file(QString::fromStdString(
        niratan::dictionary::search_history_path(niratan::storage::data_root()).string()));
    if (!file.open(QIODevice::ReadOnly)) {
        return 0;
    }
    return QJsonDocument::fromJson(file.readAll())
        .array()
        .at(0)
        .toObject()
        .value("date")
        .toDouble();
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

class DictionarySearchHistoryViewTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void search_select_remove_and_clear();

   private:
    // Types into the search bar and presses Return, as the owner does.
    void submit(const QString& text);

    QQuickWindow* window_ = nullptr;
    QQuickItem* field_ = nullptr;
};

void DictionarySearchHistoryViewTest::initTestCase() {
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
          QByteArray(R"([["decide","","","v",0,["to make up one's mind"],1,""],)"
                     R"(["school","","","",0,["a place to learn"],2,""]])")}});
    const auto imported =
        niratan::dictionary::DictionaryStore(niratan::storage::dictionaries_root()).import_zip(zip);
    QVERIFY2(imported.ok, imported.error.c_str());
    niratan::profiles::ProfileRepository profiles{root};
    const auto directory = profiles.profile_directory(std::string("default-ja"));
    QVERIFY(directory.has_value());
    QVERIFY(write_probe_config(*directory));
}

void DictionarySearchHistoryViewTest::submit(const QString& text) {
    QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, center(field_));
    QTRY_VERIFY(field_->hasActiveFocus());
    QTest::keyClick(window_, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClick(window_, Qt::Key_Backspace);
    QCOMPARE(field_->property("text").toString(), QString());
    // QTest::keyClicks takes a widget; a window gets one key per character.
    for (const QChar character : text) {
        QTest::keyClick(window_, character.toLatin1());
    }
    QCOMPARE(field_->property("text").toString(), text);
    QTest::keyClick(window_, Qt::Key_Return);
}

// B10, covering B2 and B4 to B8 in the window.
void DictionarySearchHistoryViewTest::search_select_remove_and_clear() {
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.loadFromModule(QStringLiteral("Niratan"), QStringLiteral("MainWindow"));
    std::unique_ptr<QObject> object(
        component.createWithInitialProperties({{QStringLiteral("sectionIndex"), 1}}));
    QVERIFY2(object, qPrintable(component.errorString()));
    window_ = qobject_cast<QQuickWindow*>(object.get());
    QVERIFY(window_);
    window_->resize(1100, 760);
    QVERIFY(QTest::qWaitForWindowExposed(window_));
    window_->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(window_));
    QQuickItem* content = window_->contentItem();
    QTRY_VERIFY((field_ = named(content, QStringLiteral("field"))) != nullptr);
    QObject* model = nullptr;
    QTRY_VERIFY((model = window_->findChild<QObject*>(QStringLiteral("popupModel"))) != nullptr);
    QVERIFY(!shown(named(content, QStringLiteral("searchHistory"))));

    // A search with results is remembered and the history stays hidden while
    // the results show.
    submit(QStringLiteral("decide"));
    QTRY_VERIFY(model->property("hasResults").toBool());
    QTRY_COMPARE(stored_terms(), QStringList{"decide"});
    QVERIFY(stored_bytes().contains('\n'));
    QVERIFY(!shown(named(content, QStringLiteral("searchHistory"))));
    const double first_date = stored_first_date();

    // An empty query shows the history under Today with Clear.
    submit(QString());
    QTRY_VERIFY(!model->property("hasResults").toBool());
    QQuickItem* list = nullptr;
    QTRY_VERIFY(shown(list = named(content, QStringLiteral("searchHistory"))));
    QTRY_COMPARE(row_terms(list), QStringList{"decide"});
    const auto headers = shown_named(list, QStringLiteral("searchHistoryHeader"));
    QCOMPARE(headers.size(), 1);
    QVERIFY2(texts(headers.first()).contains(QStringLiteral("Today")),
             qPrintable(texts(headers.first()).join(QStringLiteral(" | "))));
    QVERIFY(shown(named(headers.first(), QStringLiteral("searchHistoryClear"))));
    auto* row = row_for(list, QStringLiteral("decide"));
    QVERIFY(row);
    QVERIFY(shown(named(row, QStringLiteral("searchHistoryIcon"))));
    QVERIFY(QRect(QPoint(), window_->size()).contains(center(row)));

    // Choosing the row searches for it again and moves it first.
    QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, center(row));
    QTRY_VERIFY(model->property("hasResults").toBool());
    QCOMPARE(field_->property("text").toString(), QStringLiteral("decide"));
    QCOMPARE(model->property("lastQuery").toString(), QStringLiteral("decide"));
    QTRY_VERIFY(!shown(named(content, QStringLiteral("searchHistory"))));
    QCOMPARE(stored_terms(), QStringList{"decide"});
    QVERIFY(stored_first_date() >= first_date);

    // The row's visible Remove control.
    submit(QString());
    QTRY_VERIFY(shown(list = named(content, QStringLiteral("searchHistory"))));
    QTRY_VERIFY((row = row_for(list, QStringLiteral("decide"))) != nullptr);
    auto* remove = named(row, QStringLiteral("searchHistoryRemove"));
    QVERIFY(shown(remove));
    QAccessibleInterface* accessible = QAccessible::queryAccessibleInterface(remove);
    QVERIFY(accessible);
    QCOMPARE(accessible->text(QAccessible::Name), QStringLiteral("Remove"));
    QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, center(remove));
    QTRY_COMPARE(stored_terms(), QStringList{});
    QTRY_VERIFY(!shown(named(content, QStringLiteral("searchHistory"))));
    QVERIFY(!model->property("hasResults").toBool());

    // Two terms; the context menu's Remove drops only the clicked one.
    submit(QStringLiteral("decide"));
    QTRY_VERIFY(model->property("hasResults").toBool());
    submit(QStringLiteral("school"));
    QTRY_COMPARE(stored_terms(), (QStringList{"school", "decide"}));
    submit(QString());
    QTRY_VERIFY(shown(list = named(content, QStringLiteral("searchHistory"))));
    QTRY_COMPARE(row_terms(list), (QStringList{"school", "decide"}));
    QQuickItem* school = row_for(list, QStringLiteral("school"));
    QQuickItem* decide = row_for(list, QStringLiteral("decide"));
    QVERIFY(school);
    QVERIFY(decide);
    QTRY_VERIFY(decide->mapToScene({}).y() > school->mapToScene({}).y());
    QTest::mouseClick(window_, Qt::RightButton, Qt::NoModifier, center(decide));
    QQuickItem* action = nullptr;
    QTRY_VERIFY(shown(action = named(content, QStringLiteral("searchHistoryRemoveAction"))));
    QVERIFY(texts(action).contains(QStringLiteral("Remove")));
    QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, center(action));
    QTRY_COMPARE(stored_terms(), QStringList{"school"});
    QTRY_COMPARE(row_terms(list), QStringList{"school"});

    // Clear empties the list and saves [].
    auto* clear = named(list, QStringLiteral("searchHistoryClear"));
    QVERIFY(shown(clear));
    QVERIFY(texts(clear).contains(QStringLiteral("Clear")));
    QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, center(clear));
    QTRY_VERIFY(!shown(named(content, QStringLiteral("searchHistory"))));
    const QJsonDocument document = QJsonDocument::fromJson(stored_bytes());
    QVERIFY(document.isArray());
    QCOMPARE(document.array(), QJsonArray{});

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
    QQuickStyle::setStyle(QStringLiteral("NiratanStyle"));
    DictionarySearchHistoryViewTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_dictionary_search_history_view.moc"
