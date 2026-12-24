// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Anki settings page in the real MainWindow with real mouse events: a
// queued card is removed through a visible Remove control or a context menu.

#include <QAccessible>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QStringList>
#include <QStyleHints>
#include <QTest>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <clocale>
#include <map>
#include <memory>
#include <string>

#include "anki_stub.h"
#include "data_root.h"
#include "services/anki/anki_config.h"
#include "services/anki/note_queue.h"
#include "services/profiles/profile_repository.h"
#include "services/storage/app_paths.h"
#include "viewmodels/anki/anki_queue_backend.h"
#include "viewmodels/reader/reader_view_model.h"
#include "views/dictionary/audio_scheme_handler.h"
#include "views/reader/reader_scheme_handler.h"
#include "../support/click_ready.h"
#include "../support/quick_items.h"
#include "../support/qml_test_app.h"

using niratan::anki::AnkiConfigStore;
using niratan::anki::QueuedNote;
using niratan::profiles::ProfileRepository;
using niratan::storage::data_root;
using niratan::test::AnkiStub;
using niratan::test::TempDataRoot;
using niratan::viewmodels::AnkiQueueBackend;

namespace {

constexpr double first_added = 818000000.0;

QStringList g_warnings;

void collect_warnings(QtMsgType type, const QMessageLogContext&, const QString& message) {
    if (type != QtDebugMsg && type != QtInfoMsg && message.contains(QStringLiteral(".qml"))) {
        g_warnings.append(message);
    }
}

bool shown(QQuickItem* item) {
    return item != nullptr && item->isVisible() && item->opacity() > 0;
}

QQuickItem* visual_item(QQuickItem* item, const QString& name) {
    return niratan::test::item_named(item, name);
}

QStringList texts(QQuickItem* item) {
    return niratan::test::visible_texts(item);
}

// The visible item named `name` that shows `text` somewhere inside it.
QQuickItem* item_with_text(QQuickItem* item, const QString& name, const QString& text) {
    if (!item->isVisible()) {
        return nullptr;
    }
    if (item->objectName() == name && texts(item).contains(text)) {
        return item;
    }
    for (auto* child : item->childItems()) {
        if (auto* found = item_with_text(child, name, text)) {
            return found;
        }
    }
    return nullptr;
}

QPoint center(QQuickItem* item) {
    return item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint();
}

bool inside(QQuickWindow* window, QQuickItem* item) {
    return QRect(QPoint(), window->size()).contains(center(item));
}

void click(QQuickWindow* window, QQuickItem* item, Qt::MouseButton button = Qt::LeftButton) {
    QVERIFY(niratan::test::wait_until_clickable(item));
    QTest::mouseClick(window, button, Qt::NoModifier, center(item));
}

QueuedNote queued(const std::string& word, double added) {
    return {{word, "Custom", "Reading", added}, {{"Word", word}}, {}, {}};
}

QStringList stored_words() {
    QFile file(QString::fromStdString(niratan::anki::note_queue_path(data_root()).string()));
    QStringList words;
    if (!file.open(QIODevice::ReadOnly)) {
        return words;
    }
    for (const auto& entry : QJsonDocument::fromJson(file.readAll()).array()) {
        words.append(entry.toObject().value("pending").toObject().value("word").toString());
    }
    return words;
}

// Saves an AnkiConnect address without any known decks.
bool save_settings(const std::string& url) {
    ProfileRepository profiles{data_root()};
    AnkiConfigStore store{data_root(), profiles};
    store.settings().transport->url = url;
    return store.save().ok;
}

}  // namespace

class SettingsAnkiQueueTest : public QObject {
    Q_OBJECT

   private slots:
    void init();
    void cleanup();
    void remove_control_and_context_menu_drop_the_entry();
    void a_double_click_on_remove_drops_one_card();
    void the_page_says_when_anki_does_not_answer();
    void the_first_fetch_starts_without_a_question();

   private:
    // Opens Settings > Anki in a fresh MainWindow; null on failure.
    QQuickWindow* open_anki_page();
    QQuickItem* content() const { return window_->contentItem(); }
    QQuickItem* open_queue_page();

    std::unique_ptr<TempDataRoot> root_;
    std::unique_ptr<AnkiStub> anki_;
    std::unique_ptr<QQmlEngine> engine_;
    std::unique_ptr<QObject> object_;
    QQuickWindow* window_ = nullptr;
    std::weak_ptr<AnkiQueueBackend> owner_;
};

void SettingsAnkiQueueTest::init() {
    root_ = std::make_unique<TempDataRoot>();
    QVERIFY(root_->isValid());
    anki_ = std::make_unique<AnkiStub>();
    QVERIFY(anki_->server.isListening());
    anki_->responses["version"] = {{"result", 6}};
    g_warnings.clear();
}

void SettingsAnkiQueueTest::cleanup() {
    object_.reset();
    window_ = nullptr;
    engine_.reset();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    // The next test has its own data root, so its queue owner must be new.
    QTRY_VERIFY(owner_.expired());
    anki_.reset();
    root_.reset();
    QVERIFY2(g_warnings.isEmpty(), qPrintable(g_warnings.join(QLatin1Char('\n'))));
}

QQuickWindow* SettingsAnkiQueueTest::open_anki_page() {
    engine_ = std::make_unique<QQmlEngine>();
    QQmlComponent component(engine_.get());
    component.loadFromModule(QStringLiteral("Niratan"), QStringLiteral("MainWindow"));
    object_.reset(component.createWithInitialProperties({{QStringLiteral("sectionIndex"), 4}}));
    if (!object_) {
        qWarning("%s", qPrintable(component.errorString()));
        return nullptr;
    }
    window_ = qobject_cast<QQuickWindow*>(object_.get());
    if (!window_) {
        return nullptr;
    }
    window_->resize(1100, 760);
    if (!QTest::qWaitForWindowExposed(window_)) {
        return nullptr;
    }
    auto* row = visual_item(content(), QStringLiteral("settingsRow-anki"));
    if (!row) {
        return nullptr;
    }
    click(window_, row);
    if (!QTest::qWaitFor([this] { return visual_item(content(), QStringLiteral("settings-anki")); },
                         3000)) {
        return nullptr;
    }
    return window_;
}

QQuickItem* SettingsAnkiQueueTest::open_queue_page() {
    QQuickItem* row = nullptr;
    if (!QTest::qWaitFor(
            [&] { return shown(row = visual_item(content(), QStringLiteral("ankiQueueRow"))); },
            3000)) {
        return nullptr;
    }
    click(window_, row);
    QQuickItem* page = nullptr;
    const bool opened = QTest::qWaitFor(
        [&] { return shown(page = visual_item(content(), QStringLiteral("settings-ankiQueue"))); },
        3000);
    return opened ? page : nullptr;
}

// The visible Remove control and the context menu's Remove each drop
// that entry from the stored queue.
void SettingsAnkiQueueTest::remove_control_and_context_menu_drop_the_entry() {
    QVERIFY(save_settings(anki_->url()));
    anki_->server.close();
    const auto owner = AnkiQueueBackend::shared();
    owner_ = owner;
    owner->queue().add(queued("first", first_added));
    owner->queue().add(queued("second", first_added + 60));
    owner->queue().add(queued("third", first_added + 120));
    QVERIFY(open_anki_page());
    QQuickItem* page = open_queue_page();
    QVERIFY(page);

    auto* first = item_with_text(page, QStringLiteral("ankiQueuedRow"), QStringLiteral("first"));
    QVERIFY(first);
    auto* remove = visual_item(first, QStringLiteral("ankiQueuedRemove"));
    QVERIFY(shown(remove));
    QAccessibleInterface* accessible = QAccessible::queryAccessibleInterface(remove);
    QVERIFY(accessible);
    QCOMPARE(accessible->text(QAccessible::Name), QStringLiteral("Remove"));
    QVERIFY(inside(window_, remove));
    click(window_, remove);
    QTRY_COMPARE(stored_words(), (QStringList{"second", "third"}));
    QTRY_VERIFY(!item_with_text(page, QStringLiteral("ankiQueuedRow"), QStringLiteral("first")));

    QQuickItem* second = nullptr;
    QTRY_VERIFY(
        (second = item_with_text(page, QStringLiteral("ankiQueuedRow"), QStringLiteral("second"))));
    auto* third = item_with_text(page, QStringLiteral("ankiQueuedRow"), QStringLiteral("third"));
    QVERIFY(third);
    // The rows were rebuilt; wait until they are laid out apart.
    QTRY_VERIFY(third->mapToScene({}).y() > second->mapToScene({}).y());
    click(window_, second, Qt::RightButton);
    QQuickItem* action = nullptr;
    QTRY_VERIFY(shown(action = visual_item(content(), QStringLiteral("ankiQueuedRemoveAction"))));
    QVERIFY(texts(action).contains(QStringLiteral("Remove")));
    click(window_, action);
    QTRY_COMPARE(stored_words(), (QStringList{"third"}));
    QCOMPARE(owner->queue().notes().size(), std::size_t(1));
}

// The rows move up once a card is gone, so the second click of a double click
// lands on the next card's Remove control.
void SettingsAnkiQueueTest::a_double_click_on_remove_drops_one_card() {
    QVERIFY(save_settings(anki_->url()));
    anki_->server.close();
    const auto owner = AnkiQueueBackend::shared();
    owner_ = owner;
    owner->queue().add(queued("first", first_added));
    owner->queue().add(queued("second", first_added + 60));
    QVERIFY(open_anki_page());
    QQuickItem* page = open_queue_page();
    QVERIFY(page);

    // However long the rows take to move up, the second click is still part of
    // the double click.
    QStyleHints* hints = QGuiApplication::styleHints();
    const auto restore = qScopeGuard([hints, interval = hints->mouseDoubleClickInterval()] {
        hints->setMouseDoubleClickInterval(interval);
    });
    hints->setMouseDoubleClickInterval(60000);

    auto* remove = visual_item(page, QStringLiteral("ankiQueuedRemove"));
    QVERIFY(niratan::test::wait_until_clickable(remove));
    const QPoint place = center(remove);
    QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, place);
    QTRY_COMPARE(stored_words(), QStringList{"second"});
    QTRY_VERIFY((remove = visual_item(page, QStringLiteral("ankiQueuedRemove"))) != nullptr &&
                center(remove) == place);
    QTest::mouseClick(window_, Qt::LeftButton, Qt::NoModifier, place);
    QCOMPARE(stored_words(), QStringList{"second"});
}

// Nothing listens at the saved address. The page's own check stays silent; the
// buttons answer where they were pressed. A card Anki refused shows on the
// first page.
void SettingsAnkiQueueTest::the_page_says_when_anki_does_not_answer() {
    QVERIFY(save_settings(anki_->url()));
    anki_->server.close();
    const auto owner = AnkiQueueBackend::shared();
    owner_ = owner;
    owner->queue().add(queued("first", first_added));
    owner->queue().add(queued("second", first_added + 60));
    owner->queue().set_error("model was not found", owner->queue().notes().back().pending);
    QVERIFY(open_anki_page());
    QQuickItem* row = nullptr;
    QTRY_VERIFY(shown(row = visual_item(content(), QStringLiteral("ankiQueueRow"))));
    QVERIFY(texts(row).contains(QStringLiteral("1 could not be sent")));

    const QString message =
        QStringLiteral("AnkiConnect is not connected. Please start Anki and try again.");
    // Longer than a refused connection takes.
    QTest::qWait(500);
    QVERIFY(!texts(content()).contains(message));
    click(window_, visual_item(content(), QStringLiteral("ankiConnect")));
    QTRY_VERIFY(texts(content()).contains(message));

    QQuickItem* page = open_queue_page();
    QVERIFY(page);
    click(window_, visual_item(page, QStringLiteral("ankiQueueSendNow")));
    QTRY_VERIFY(texts(page).contains(message));
}

// Without saved decks there is nothing a fetch could replace; with them the
// page asks first.
void SettingsAnkiQueueTest::the_first_fetch_starts_without_a_question() {
    QVERIFY(save_settings(anki_->url()));
    anki_->responses["deckNames"] = {{"result", QJsonArray{"Default"}}};
    anki_->responses["modelNames"] = {{"result", QJsonArray{"Custom"}}};
    anki_->model_field_responses["Custom"] = {{"result", QJsonArray{"Word"}}};
    owner_ = AnkiQueueBackend::shared();
    QVERIFY(open_anki_page());
    QQuickItem* fetch = nullptr;
    QTRY_VERIFY(shown(fetch = visual_item(content(), QStringLiteral("ankiFetch"))));
    anki_->deferred_action = QStringLiteral("deckNames");
    click(window_, fetch);
    QTRY_VERIFY_WITH_TIMEOUT(anki_->deferred_socket, 3000);
    QVERIFY(!fetch->isEnabled());
    QVERIFY(fetch->property("busy").toBool());
    anki_->release_response();
    QTRY_VERIFY(shown(visual_item(content(), QStringLiteral("ankiDeckPicker"))));
    QTRY_VERIFY(fetch->isEnabled());

    anki_->requests.clear();
    click(window_, fetch);
    QTRY_VERIFY(texts(content()).contains(QStringLiteral("Fetch from Anki?")));
    QVERIFY(anki_->requests.isEmpty());
}

int main(int argc, char* argv[]) {
    TempDataRoot root;
    if (!root.isValid()) {
        return 1;
    }
    niratan::ui::register_popup_url_schemes();
    niratan::ui::register_reader_url_schemes();
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    niratan::test::configure_qml_test_app();
    niratan::viewmodels::ReaderViewModel::instance(0);
    qInstallMessageHandler(collect_warnings);
    SettingsAnkiQueueTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_settings_anki_queue.moc"
