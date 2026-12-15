// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Anki settings page in the real MainWindow with real mouse events.
// Follows Hoshi Reader 3faf24c Features/Settings/Anki/AnkiView.swift (the
// "Waiting to Send" section) and AnkiQueueView.swift (rows, onDelete with
// deleteDisabled(isSending), Send Now, the empty state, the title), and
// 8a2bac8 AnkiView.swift and AnkiConnectView.swift (sections gated on
// availableDecks instead of isConnected), with the task's desktop removal
// (a visible Remove control and a context menu) and subpage decisions.

#include <QAccessible>
#include <QColor>
#include <QDateTime>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStringList>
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

using niratan::anki::AnkiConfigStore;
using niratan::anki::QueuedNote;
using niratan::profiles::ProfileRepository;
using niratan::storage::data_root;
using niratan::test::AnkiStub;
using niratan::test::TempDataRoot;
using niratan::viewmodels::AnkiQueueBackend;

namespace {

// Seconds between 1970-01-01 and Swift's reference date 2001-01-01, both UTC.
constexpr double reference_offset = 978307200;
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
    if (item->objectName() == name) {
        return item;
    }
    for (auto* child : item->childItems()) {
        if (auto* found = visual_item(child, name)) {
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

// Saves an AnkiConnect address and, unless empty, the listed decks.
bool save_settings(const std::string& url, bool with_decks) {
    ProfileRepository profiles{data_root()};
    AnkiConfigStore store{data_root(), profiles};
    auto& settings = store.settings();
    settings.transport->url = url;
    if (with_decks) {
        settings.selected_deck = "Reading";
        settings.selected_note_type = "Custom";
        settings.available_decks = {"Default", "Reading"};
        settings.available_note_types = {{"Custom", {"Word", "Sentence"}}};
        settings.field_mappings = {{"Word", "{expression}"}};
    }
    return store.save().ok;
}

std::string saved_deck() {
    ProfileRepository profiles{data_root()};
    AnkiConfigStore store{data_root(), profiles};
    store.load();
    return store.settings().selected_deck.value_or("");
}

std::string saved_url() {
    ProfileRepository profiles{data_root()};
    AnkiConfigStore store{data_root(), profiles};
    store.load();
    const auto& transport = store.settings().transport;
    return transport && transport->url ? *transport->url : std::string{};
}

}  // namespace

class SettingsAnkiQueueTest : public QObject {
    Q_OBJECT

   private slots:
    void init();
    void cleanup();
    void waiting_row_follows_the_queue_and_opens_queued_cards();
    void rows_show_the_word_and_the_error_or_the_date();
    void remove_control_and_context_menu_drop_the_entry();
    void send_now_disables_while_sending_then_shows_the_empty_state();
    void saved_decks_show_the_sections_while_disconnected();
    void no_decks_hide_the_sections_while_disconnected();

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
    object_.reset(component.createWithInitialProperties({{QStringLiteral("sectionIndex"), 3}}));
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

// B4, B9: AnkiView 3faf24c shows "Waiting to Send" with the count only for a
// non-empty queue, and the link opens "Queued Cards".
void SettingsAnkiQueueTest::waiting_row_follows_the_queue_and_opens_queued_cards() {
    QVERIFY(save_settings(anki_->url(), false));
    anki_->server.close();
    const auto owner = AnkiQueueBackend::shared();
    owner_ = owner;
    QVERIFY(open_anki_page());
    QTest::qWait(200);
    QVERIFY(!shown(visual_item(content(), QStringLiteral("ankiQueueRow"))));
    QVERIFY(!texts(content()).contains(QStringLiteral("Waiting to Send")));

    owner->queue().add(queued("first", first_added));
    QQuickItem* row = nullptr;
    QTRY_VERIFY(shown(row = visual_item(content(), QStringLiteral("ankiQueueRow"))));
    QTRY_VERIFY(texts(row).contains(QStringLiteral("1")));
    QVERIFY(texts(row).contains(QStringLiteral("Waiting to Send")));
    owner->queue().add(queued("second", first_added + 60));
    QTRY_VERIFY(texts(row).contains(QStringLiteral("2")));
    QVERIFY(inside(window_, row));

    QQuickItem* page = open_queue_page();
    QVERIFY(page);
    QVERIFY(texts(content()).contains(QStringLiteral("Queued Cards")));
    QVERIFY(item_with_text(page, QStringLiteral("ankiQueuedRow"), QStringLiteral("first")));
    QVERIFY(item_with_text(page, QStringLiteral("ankiQueuedRow"), QStringLiteral("second")));
}

// B5: a row is the word, then the last error, or else the added date as
// month, day, hour and minute.
void SettingsAnkiQueueTest::rows_show_the_word_and_the_error_or_the_date() {
    QVERIFY(save_settings(anki_->url(), false));
    anki_->server.close();
    const auto owner = AnkiQueueBackend::shared();
    owner_ = owner;
    owner->queue().add(queued("dated", first_added));
    owner->queue().add(queued("failed", first_added + 60));
    owner->queue().set_error("model was not found", queued("failed", first_added + 60).pending);
    QVERIFY(open_anki_page());
    QQuickItem* page = open_queue_page();
    QVERIFY(page);

    auto* dated = item_with_text(page, QStringLiteral("ankiQueuedRow"), QStringLiteral("dated"));
    QVERIFY(dated);
    QVERIFY(!shown(visual_item(dated, QStringLiteral("ankiQueuedError"))));
    auto* date = visual_item(dated, QStringLiteral("ankiQueuedDate"));
    QVERIFY(shown(date));
    const QDateTime added =
        QDateTime::fromMSecsSinceEpoch(qint64((reference_offset + first_added) * 1000))
            .toLocalTime();
    const QString date_text = date->property("text").toString();
    QVERIFY2(date_text.contains(QString::number(added.date().day())), qPrintable(date_text));
    QVERIFY2(date_text.contains(
                 QStringLiteral("%1").arg(added.time().minute(), 2, 10, QLatin1Char('0'))),
             qPrintable(date_text));
    QVERIFY2(!date_text.contains(QString::number(added.date().year())), qPrintable(date_text));

    auto* failed = item_with_text(page, QStringLiteral("ankiQueuedRow"), QStringLiteral("failed"));
    QVERIFY(failed);
    auto* error = visual_item(failed, QStringLiteral("ankiQueuedError"));
    QVERIFY(shown(error));
    QCOMPARE(error->property("text").toString(), QStringLiteral("model was not found"));
    QVERIFY(!shown(visual_item(failed, QStringLiteral("ankiQueuedDate"))));
    QVERIFY(error->property("color").value<QColor>() != date->property("color").value<QColor>());
}

// B7, B9: the visible Remove control and the context menu's Remove each drop
// that entry from the stored queue.
void SettingsAnkiQueueTest::remove_control_and_context_menu_drop_the_entry() {
    QVERIFY(save_settings(anki_->url(), false));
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

// B6, B7: Send Now pings; while the pass runs it is disabled with a busy
// indicator and rows cannot be removed. An empty queue shows "No Queued Cards"
// and no Send Now.
void SettingsAnkiQueueTest::send_now_disables_while_sending_then_shows_the_empty_state() {
    const quint16 port = anki_->server.serverPort();
    QVERIFY(save_settings(anki_->url(), false));
    anki_->server.close();
    QVERIFY(saved_url().ends_with(":" + std::to_string(port)));
    const auto owner = AnkiQueueBackend::shared();
    owner_ = owner;
    owner->queue().add(queued("first", first_added));
    QVERIFY(open_anki_page());
    QQuickItem* page = open_queue_page();
    QVERIFY(page);
    QTRY_VERIFY(!owner->reachability().reachable());
    QVERIFY(!shown(visual_item(page, QStringLiteral("ankiQueueEmpty"))));

    auto* send = visual_item(page, QStringLiteral("ankiQueueSendNow"));
    QVERIFY(shown(send));
    auto* row = item_with_text(page, QStringLiteral("ankiQueuedRow"), QStringLiteral("first"));
    QVERIFY(row);
    // The page lays out its sections after it shows; click where Send Now ends up.
    QTRY_VERIFY(row->height() > 0 &&
                send->mapToScene({}).y() >= row->mapToScene({}).y() + row->height());
    QVERIFY(texts(send).contains(QStringLiteral("Send Now")));
    QVERIFY(send->isEnabled());
    QVERIFY(!shown(visual_item(page, QStringLiteral("ankiQueueSendBusy"))));

    QVERIFY(anki_->server.listen(QHostAddress::LocalHost, port));
    anki_->deferred_action = QStringLiteral("multi");
    anki_->responses["multi"] = {{"result", QJsonArray{QJsonObject{{"result", 5}}}}};
    QVERIFY(inside(window_, send));
    click(window_, send);
    QTRY_COMPARE(anki_->actions(), (QStringList{"version", "multi"}));
    QTRY_VERIFY(!send->isEnabled());
    QVERIFY(shown(visual_item(page, QStringLiteral("ankiQueueSendBusy"))));
    auto* remove = visual_item(row, QStringLiteral("ankiQueuedRemove"));
    QVERIFY(remove);
    QVERIFY(!remove->isEnabled());
    click(window_, remove);
    click(window_, send);
    QTest::qWait(200);
    QCOMPARE(anki_->actions(), (QStringList{"version", "multi"}));
    QCOMPARE(stored_words(), QStringList{"first"});

    anki_->release_response();
    QQuickItem* empty = nullptr;
    QTRY_VERIFY(shown(empty = visual_item(page, QStringLiteral("ankiQueueEmpty"))));
    QVERIFY(texts(empty).contains(QStringLiteral("No Queued Cards")));
    QVERIFY(!shown(visual_item(page, QStringLiteral("ankiQueueSendNow"))));
    QVERIFY(!item_with_text(page, QStringLiteral("ankiQueuedRow"), QStringLiteral("first")));
    QCOMPARE(stored_words(), QStringList{});
}

// B8: 8a2bac8 gates the card sections on availableDecks; D1 shows Refresh
// when connected or when decks exist. A deck change made offline is saved.
void SettingsAnkiQueueTest::saved_decks_show_the_sections_while_disconnected() {
    QVERIFY(save_settings(anki_->url(), true));
    anki_->server.close();
    owner_ = AnkiQueueBackend::shared();
    QVERIFY(open_anki_page());
    auto* page = visual_item(content(), QStringLiteral("settings-anki"));
    QVERIFY(page);
    QTest::qWait(300);
    const QStringList shown_texts = texts(page);
    QVERIFY2(shown_texts.contains(QStringLiteral("Status: Not connected")),
             qPrintable(shown_texts.join(QStringLiteral(" | "))));
    for (const QString& title :
         {QStringLiteral("Refresh"), QStringLiteral("AnkiConnect Settings"),
          QStringLiteral("Config"), QStringLiteral("Settings"), QStringLiteral("Fields")}) {
        QVERIFY2(shown_texts.contains(title),
                 qPrintable(title + QStringLiteral(" missing: ") +
                            shown_texts.join(QStringLiteral(" | "))));
    }
    auto* deck = visual_item(page, QStringLiteral("ankiDeckPicker"));
    QVERIFY(shown(deck));
    QVERIFY(deck->isEnabled());
    QCOMPARE(deck->property("model").toStringList(), (QStringList{"Default", "Reading"}));
    QVERIFY(QMetaObject::invokeMethod(deck, "activated", Q_ARG(int, 0)));
    QTRY_COMPARE(saved_deck(), std::string("Default"));
}

void SettingsAnkiQueueTest::no_decks_hide_the_sections_while_disconnected() {
    QVERIFY(save_settings(anki_->url(), false));
    anki_->server.close();
    owner_ = AnkiQueueBackend::shared();
    QVERIFY(open_anki_page());
    auto* page = visual_item(content(), QStringLiteral("settings-anki"));
    QVERIFY(page);
    QTest::qWait(300);
    const QStringList shown_texts = texts(page);
    QVERIFY(shown_texts.contains(QStringLiteral("Status: Not connected")));
    for (const QString& title :
         {QStringLiteral("Refresh"), QStringLiteral("AnkiConnect Settings"),
          QStringLiteral("Config"), QStringLiteral("Settings"), QStringLiteral("Fields")}) {
        QVERIFY2(!shown_texts.contains(title), qPrintable(title + QStringLiteral(" shown")));
    }
    QVERIFY(!shown(visual_item(page, QStringLiteral("ankiDeckPicker"))));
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
    std::setlocale(LC_NUMERIC, "C");
    QGuiApplication::setApplicationName(QStringLiteral("NiratanTest"));
    QGuiApplication::setOrganizationName(QStringLiteral("niratan"));
    QQuickStyle::setStyle(QStringLiteral("NiratanStyle"));
    niratan::viewmodels::ReaderViewModel::instance(0);
    qInstallMessageHandler(collect_warnings);
    SettingsAnkiQueueTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_settings_anki_queue.moc"
