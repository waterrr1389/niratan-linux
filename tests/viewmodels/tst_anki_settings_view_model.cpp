// SPDX-License-Identifier: GPL-3.0-or-later
//
// Settings commands save through the real store and use a loopback AnkiConnect stub.

#include "viewmodels/anki/anki_settings_view_model.h"

#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTest>
#include <QVariantList>

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "anki_stub.h"
#include "data_root.h"
#include "services/anki/anki_config.h"
#include "services/anki/note_queue.h"
#include "services/profiles/profile_repository.h"
#include "services/storage/app_paths.h"
#include "viewmodels/anki/anki_queue_backend.h"
#include "../support/file_io.h"

using niratan::anki::AnkiConfigStore;
using niratan::anki::AnkiSettings;
using niratan::anki::DuplicateScope;
using niratan::profiles::ContentLanguage;
using niratan::profiles::ProfileRepository;
using niratan::storage::data_root;
using niratan::test::AnkiStub;
using niratan::test::TempDataRoot;
using niratan::viewmodels::AnkiSettingsViewModel;

namespace {

struct Fixture {
    TempDataRoot data;
    AnkiStub anki;
    ProfileRepository profiles{data_root()};
    AnkiConfigStore store{data_root(), profiles};

    Fixture() {
        auto& settings = store.settings();
        settings.selected_deck = "Reading";
        settings.selected_note_type = "Custom";
        settings.available_decks = {"Default", "Reading"};
        settings.available_note_types = {{"Custom", {"Word", "Sentence"}}};
        settings.field_mappings = {{"Word", "{expression}"}};
        settings.transport->url = anki.url();
        anki.responses["version"] = {{"result", 6}};
    }

    bool save() { return data.isValid() && anki.server.isListening() && store.save().ok; }

    AnkiSettings saved() const {
        ProfileRepository current(data_root());
        AnkiConfigStore reader(data_root(), current);
        reader.load();
        return reader.settings();
    }
};

using niratan::test::write_bytes;

}  // namespace

class AnkiSettingsViewModelTest : public QObject {
    Q_OBJECT

   private slots:
    void next_open_loads_new_active_profile_but_keeps_shared_values();
    void fetch_short_circuits_on_a_bad_list_data();
    void fetch_short_circuits_on_a_bad_list();
    void fetch_requests_fields_in_order_and_applies_usable_metadata();
    void a_failed_save_shows_the_store_error();
    void open_saves_only_changed_autofill_mappings();
    void a_connecting_ping_sends_the_shared_queue();
    void the_queue_transport_follows_the_saved_address_and_key();
    void queued_notes_follow_the_shared_queue();
    void remove_queued_drops_that_row_and_its_unshared_media();
    void send_now_pings_and_sending_spans_the_pass();
    void only_an_asked_connection_reports_that_anki_is_absent();
    void a_new_address_or_key_ends_the_connection();
};

// Each profile has its own Anki configuration; a change applies on the next open.
void AnkiSettingsViewModelTest::next_open_loads_new_active_profile_but_keeps_shared_values() {
    Fixture f;
    f.store.settings().tags = "original tags";
    f.store.settings().transport->api_key = "shared";
    QVERIFY(f.save());
    const auto initial = f.profiles.active_profile().id;
    const auto other = f.profiles.create_profile("Other", ContentLanguage::japanese, initial);
    QVERIFY(other.profile);
    AnkiConfigStore other_store(data_root(), f.profiles);
    other_store.load();
    other_store.activate_profile(other.profile->id);
    other_store.settings().tags = "other tags";
    other_store.settings().selected_deck = "Default";
    other_store.settings().field_mappings = {{"Sentence", "{sentence}"}};
    other_store.settings().transport->duplicate_scope = DuplicateScope::deck;
    QVERIFY(other_store.save().ok);
    QVERIFY(!f.profiles.set_active_profile(initial));

    AnkiSettingsViewModel model;
    model.open();
    QTRY_VERIFY_WITH_TIMEOUT(model.connected(), 1500);
    QCOMPARE(model.tags(), QStringLiteral("original tags"));
    QVERIFY(!f.profiles.set_active_profile(other.profile->id));
    QCOMPARE(model.tags(), QStringLiteral("original tags"));
    model.close();
    model.open();
    QCOMPARE(model.tags(), QStringLiteral("other tags"));
    QCOMPARE(model.selected_deck(), QStringLiteral("Default"));
    QCOMPARE(model.field_mappings(), (QVariantMap{{"Sentence", "{sentence}"}}));
    QCOMPARE(model.duplicate_scope(), QStringLiteral("deck"));
    QCOMPARE(model.address(), QString::fromStdString(f.anki.url()));
    QCOMPARE(model.api_key(), QStringLiteral("shared"));
    QCOMPARE(model.available_decks(), (QStringList{"Default", "Reading"}));
    QCOMPARE(model.available_note_types(), QStringList{"Custom"});
}

// A failed or malformed name list ends the fetch early.
void AnkiSettingsViewModelTest::fetch_short_circuits_on_a_bad_list_data() {
    QTest::addColumn<bool>("bad_decks");
    QTest::newRow("invalid decks stop before models") << true;
    QTest::newRow("invalid models stop before field requests") << false;
}

void AnkiSettingsViewModelTest::fetch_short_circuits_on_a_bad_list() {
    QFETCH(bool, bad_decks);
    Fixture f;
    QVERIFY(f.save());
    const auto initial = f.saved();
    f.anki.responses["deckNames"] = {
        {"result", bad_decks ? QJsonArray{"New", 3} : QJsonArray{"New"}}};
    f.anki.responses["modelNames"] = {{"result", QJsonObject{}}};
    AnkiSettingsViewModel model;
    model.open();
    QTRY_VERIFY_WITH_TIMEOUT(model.connected(), 1500);
    f.anki.requests.clear();
    model.fetchMetadata();
    QTRY_VERIFY_WITH_TIMEOUT(!model.busy(), 1500);
    QCOMPARE(f.anki.actions(),
             bad_decks ? (QStringList{"version", "deckNames"})
                       : (QStringList{"version", "deckNames", "modelNames"}));
    QVERIFY(model.connected());
    QVERIFY(model.error_message().isEmpty());
    QCOMPARE(f.saved(), initial);
}

void AnkiSettingsViewModelTest::fetch_requests_fields_in_order_and_applies_usable_metadata() {
    Fixture f;
    f.store.settings().field_mappings = {
        {"Sentence", ""}, {"Word", "{expression}"}, {"ExpressionReading", "　 "}};
    QVERIFY(f.save());
    f.anki.responses["deckNames"] = {{"result", QJsonArray{"dEfAuLt", "New", "Third"}}};
    f.anki.responses["modelNames"] = {{"result", QJsonArray{"Bad", "Empty", "Lapis", "Other"}}};
    f.anki.model_field_responses["Bad"] = {{"result", QJsonArray{"X", 1}}};
    f.anki.model_field_responses["Empty"] = {{"result", QJsonArray{}}};
    f.anki.model_field_responses["Lapis"] = {
        {"result", QJsonArray{"Sentence", "Expression", "ExpressionReading"}}};
    f.anki.model_field_responses["Other"] = {{"result", QJsonArray{"Other Field"}}};
    AnkiSettingsViewModel model;
    model.open();
    QTRY_VERIFY_WITH_TIMEOUT(model.connected(), 1500);
    f.anki.requests.clear();
    model.fetchMetadata();
    QTRY_VERIFY_WITH_TIMEOUT(!model.busy(), 1500);
    QCOMPARE(f.anki.actions(),
             (QStringList{"version", "deckNames", "modelNames", "modelFieldNames",
                          "modelFieldNames", "modelFieldNames", "modelFieldNames"}));
    for (qsizetype i = 0; i < 3; ++i) {
        QVERIFY(!f.anki.requests.at(i).contains("params"));
    }
    const QStringList models{"Bad", "Empty", "Lapis", "Other"};
    for (qsizetype i = 0; i < models.size(); ++i) {
        QCOMPARE(f.anki.requests.at(i + 3).value("params").toObject(),
                 (QJsonObject{{"modelName", models.at(i)}}));
    }
    QCOMPARE(model.available_decks(), (QStringList{"dEfAuLt", "New", "Third"}));
    QCOMPARE(model.available_note_types(), (QStringList{"Lapis", "Other"}));
    QCOMPARE(model.selected_deck(), QStringLiteral("New"));
    QCOMPARE(model.selected_note_type(), QStringLiteral("Lapis"));
    QCOMPARE(model.fields(), (QStringList{"Sentence", "Expression", "ExpressionReading"}));
    const auto persisted = f.saved();
    QCOMPARE(persisted.available_decks, (std::vector<std::string>{"dEfAuLt", "New", "Third"}));
    QCOMPARE(persisted.available_note_types,
             (std::vector<niratan::anki::NoteType>{
                 {"Lapis", {"Sentence", "Expression", "ExpressionReading"}},
                 {"Other", {"Other Field"}}}));
    QCOMPARE(persisted.selected_deck, std::optional<std::string>("New"));
    QCOMPARE(persisted.selected_note_type, std::optional<std::string>("Lapis"));
    QCOMPARE(persisted.field_mappings,
             (decltype(persisted.field_mappings){{"Sentence", ""},
                                                 {"Expression", "{expression}"},
                                                 {"ExpressionReading", "{reading}"}}));
}

// A save failure is shown in the page's error.
void AnkiSettingsViewModelTest::a_failed_save_shows_the_store_error() {
    Fixture f;
    QVERIFY(f.save());
    AnkiSettingsViewModel model;
    model.open();
    QTRY_VERIFY_WITH_TIMEOUT(model.connected(), 1500);
    const auto path = f.store.profile_config_path(f.profiles.active_profile().id);
    QVERIFY(path);
    QVERIFY(write_bytes(*path, "{"));
    const auto expected = f.store.save();
    QVERIFY(!expected.ok);
    QVERIFY(!expected.error.empty());
    QSignalSpy errors(&model, &AnkiSettingsViewModel::errorMessageChanged);
    model.setTags("cannot save");
    QCOMPARE(model.error_message(), QString::fromStdString(expected.error));
    QVERIFY(!errors.isEmpty());
    model.dismissError();
    QVERIFY(model.error_message().isEmpty());
}

// Loading or activating a profile autofills field mappings and saves only when they
// change. A failed version cannot account for that save.
void AnkiSettingsViewModelTest::open_saves_only_changed_autofill_mappings() {
    Fixture f;
    f.store.settings().selected_note_type = "Lapis";
    f.store.settings().available_note_types = {{"Lapis", {"Expression", "Sentence"}}};
    f.store.settings().field_mappings = {{"Sentence", ""}};
    f.anki.responses["version"] = {{"error", "offline"}};
    QVERIFY(f.save());
    AnkiSettingsViewModel model;
    model.open();
    QTRY_VERIFY_WITH_TIMEOUT(!model.busy(), 1500);
    QCOMPARE(f.anki.actions(), QStringList{"version"});
    QVERIFY(!model.connected());
    const auto filled = f.saved();
    QCOMPARE(filled.field_mappings,
             (decltype(filled.field_mappings){{"Expression", "{expression}"}, {"Sentence", ""}}));
    QCOMPARE(model.field_mappings(),
             (QVariantMap{{"Expression", "{expression}"}, {"Sentence", ""}}));
    model.close();

    const auto initial = f.profiles.active_profile().id;
    const auto profile = f.profiles.create_profile("Other", ContentLanguage::japanese, initial);
    QVERIFY(profile.profile);
    const auto other_path = f.store.profile_config_path(profile.profile->id);
    QVERIFY(other_path);
    QFile other(QString::fromStdString(other_path->string()));
    QVERIFY(other.open(QIODevice::ReadOnly));
    const QByteArray unchanged = other.readAll() + "\n  \n";
    other.close();
    QVERIFY(write_bytes(*other_path, unchanged));
    QVERIFY(!f.profiles.set_active_profile(profile.profile->id));
    model.open();
    QTRY_VERIFY_WITH_TIMEOUT(!model.busy(), 1500);
    QCOMPARE(f.anki.actions(), (QStringList{"version", "version"}));
    QVERIFY(!model.connected());
    QCOMPARE(f.saved().field_mappings, filled.field_mappings);
    QVERIFY(other.open(QIODevice::ReadOnly));
    QCOMPARE(other.readAll(), unchanged);
}

namespace {

niratan::anki::QueuedNote queued_note(const std::string& word) {
    return {{word, "Custom", "Reading", 1.0}, {{"Word", word}}, {}, {}};
}

QJsonArray multi_actions(const AnkiStub& anki) {
    return anki.params(QStringLiteral("multi")).value("actions").toArray();
}

}  // namespace

// The queue is sent once AnkiConnect answers; the settings page's open ping and
// Connect are such pings.
void AnkiSettingsViewModelTest::a_connecting_ping_sends_the_shared_queue() {
    Fixture f;
    QVERIFY(f.save());
    f.anki.responses["multi"] = {{"result", QJsonArray{QJsonObject{{"result", 5}}}}};
    const auto owner = niratan::viewmodels::AnkiQueueBackend::shared();
    QVERIFY(owner);
    owner->reachability().record({false, {}, "Connection refused", true});
    owner->queue().add(queued_note("first"));

    AnkiSettingsViewModel model;
    model.open();
    QTRY_VERIFY_WITH_TIMEOUT(model.connected(), 1500);
    QTRY_VERIFY_WITH_TIMEOUT(owner->queue().notes().empty(), 3000);
    QCOMPARE(f.anki.actions(), (QStringList{"version", "multi"}));
    QVERIFY(owner->reachability().reachable());

    owner->queue().add(queued_note("second"));
    f.anki.requests.clear();
    model.connectToAnki();
    QTRY_VERIFY_WITH_TIMEOUT(owner->queue().notes().empty(), 3000);
    QCOMPARE(f.anki.actions(), (QStringList{"version", "multi"}));
}

// The AnkiConnect config is read per request, so the queue's next ping and send
// use the address and key the settings page saved.
void AnkiSettingsViewModelTest::the_queue_transport_follows_the_saved_address_and_key() {
    Fixture f;
    QVERIFY(f.save());
    AnkiStub other;
    QVERIFY(other.server.isListening());
    other.responses["version"] = {{"result", 6}};
    other.responses["multi"] = {{"result", QJsonArray{QJsonObject{{"result", 5}}}}};
    const auto owner = niratan::viewmodels::AnkiQueueBackend::shared();
    QVERIFY(owner);

    AnkiSettingsViewModel model;
    model.open();
    QTRY_VERIFY_WITH_TIMEOUT(model.connected(), 1500);
    model.setAddress(QString::fromStdString(other.url()));
    model.setApiKey(QStringLiteral("secret"));
    f.anki.requests.clear();

    owner->queue().add(queued_note("first"));
    owner->ping();
    QTRY_COMPARE_WITH_TIMEOUT(other.actions(), (QStringList{"version", "multi"}), 3000);
    QVERIFY(f.anki.actions().isEmpty());
    for (const auto& request : other.requests) {
        QCOMPARE(request.value("key").toString(), QStringLiteral("secret"));
    }
    const auto actions = multi_actions(other);
    QVERIFY(!actions.isEmpty());
    QCOMPARE(actions.last().toObject().value("key").toString(), QStringLiteral("secret"));
    QTRY_VERIFY_WITH_TIMEOUT(owner->queue().notes().empty(), 3000);
}

namespace {

// Seconds between 1970-01-01 and Swift's reference date 2001-01-01, both UTC.
constexpr double reference_offset = 978307200;

niratan::anki::QueuedNote dated_note(const std::string& word, double added,
                                     std::map<std::string, std::string, std::less<>> fields = {}) {
    if (fields.empty()) {
        fields = {{"Word", word}};
    }
    return {{word, "Custom", "Reading", added}, std::move(fields), {}, {}};
}

QVariantMap row(const AnkiSettingsViewModel& model, int index) {
    return model.queued_notes().value(index).toMap();
}

QJsonArray stored_queue() {
    QFile file(QString::fromStdString(niratan::anki::note_queue_path(data_root()).string()));
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).array()
                                          : QJsonArray{};
}

}  // namespace

// The queue rows are the queued notes in order and follow every writer, including
// a send pass.
void AnkiSettingsViewModelTest::queued_notes_follow_the_shared_queue() {
    Fixture f;
    QVERIFY(f.save());
    f.anki.responses["multi"] = {{"result", QJsonArray{QJsonObject{{"result", 5}}}}};
    const auto owner = niratan::viewmodels::AnkiQueueBackend::shared();
    QVERIFY(owner);
    AnkiSettingsViewModel model;
    QSignalSpy changed(&model, &AnkiSettingsViewModel::queueChanged);
    QCOMPARE(model.queued_count(), 0);
    QCOMPARE(model.queued_notes(), QVariantList{});

    owner->queue().add(dated_note("決定", 800000000.25));
    QCOMPARE(changed.size(), 1);
    QCOMPARE(model.queued_count(), 1);
    QCOMPARE(row(model, 0).value("word").toString(), QStringLiteral("決定"));
    QCOMPARE(row(model, 0).value("lastError").toString(), QString());
    const QVariant added = row(model, 0).value("added");
    QCOMPARE(added.typeId(), QMetaType::QDateTime);
    QCOMPARE(added.toDateTime().toMSecsSinceEpoch(),
             qint64((reference_offset + 800000000.25) * 1000));

    owner->queue().add(dated_note("second", 800000100.5));
    QCOMPARE(changed.size(), 2);
    QCOMPARE(model.queued_count(), 2);
    QCOMPARE(row(model, 1).value("word").toString(), QStringLiteral("second"));

    owner->queue().set_error("model was not found", dated_note("second", 800000100.5).pending);
    QCOMPARE(changed.size(), 3);
    QCOMPARE(row(model, 1).value("lastError").toString(),
             QStringLiteral(
                 "The note type “Custom” no longer exists in Anki. Remove this card and add the "
                 "word again."));
    owner->queue().set_error("deck was not found: Reading",
                             dated_note("second", 800000100.5).pending);
    QCOMPARE(row(model, 1).value("lastError").toString(),
             QStringLiteral("The deck “Reading” no longer exists in Anki. Create it there, then "
                            "press Send Now."));
    owner->queue().set_error("cannot create note because it is empty",
                             dated_note("second", 800000100.5).pending);
    QCOMPARE(
        row(model, 1).value("lastError").toString(),
        QStringLiteral("No field of this card is filled in. Remove it and add the word again."));
    owner->queue().set_error("another error", dated_note("second", 800000100.5).pending);
    QCOMPARE(row(model, 1).value("lastError").toString(), QStringLiteral("another error"));
    QCOMPARE(row(model, 0).value("lastError").toString(), QString());

    owner->send_queued_notes();
    QTRY_COMPARE_WITH_TIMEOUT(model.queued_count(), 0, 3000);
    QCOMPARE(model.queued_notes(), QVariantList{});
    QVERIFY(changed.size() >= 8);
}

// Removing a queued note is disabled while sending.
void AnkiSettingsViewModelTest::remove_queued_drops_that_row_and_its_unshared_media() {
    Fixture f;
    QVERIFY(f.save());
    const auto owner = niratan::viewmodels::AnkiQueueBackend::shared();
    QVERIFY(owner);
    auto& queue = owner->queue();
    QVERIFY(queue.store_media("shared.mp3", "s"));
    QVERIFY(queue.store_media("own.png", "o"));
    const auto first = dated_note(
        "first", 1.0, {{"Audio", "[sound:shared.mp3]"}, {"Picture", "<img src=\"own.png\">"}});
    const auto second = dated_note("second", 2.0, {{"Audio", "[sound:shared.mp3]"}});
    queue.add(first);
    queue.add(second);
    AnkiSettingsViewModel model;

    model.removeQueued(2);
    model.removeQueued(-1);
    QCOMPARE(queue.notes().size(), std::size_t(2));

    model.removeQueued(0);
    QCOMPARE(queue.notes(), std::vector<niratan::anki::QueuedNote>{second});
    QCOMPARE(stored_queue().size(), 1);
    QCOMPARE(model.queued_count(), 1);
    QCOMPARE(model.removed_queued_count(), 1);
    model.finishRemoveQueued();
    QVERIFY(std::filesystem::exists(queue.media_directory() / "shared.mp3"));
    QVERIFY(!std::filesystem::exists(queue.media_directory() / "own.png"));

    f.anki.deferred_action = QStringLiteral("multi");
    f.anki.responses["multi"] = {
        {"result",
         QJsonArray{QJsonObject{{"result", QJsonValue::Null}}, QJsonObject{{"result", 5}}}}};
    QSignalSpy sending(&model, &AnkiSettingsViewModel::sendingChanged);
    owner->send_queued_notes();
    QTRY_VERIFY_WITH_TIMEOUT(model.sending(), 3000);
    QVERIFY(!sending.isEmpty());
    QTRY_VERIFY_WITH_TIMEOUT(f.anki.deferred_socket, 3000);
    model.removeQueued(0);
    QCOMPARE(queue.notes(), std::vector<niratan::anki::QueuedNote>{second});

    f.anki.release_response();
    QTRY_VERIFY_WITH_TIMEOUT(!model.sending(), 3000);
    QVERIFY(queue.notes().empty());
}

// "Send Now" pings even while AnkiConnect was last seen unreachable; the button is
// disabled while sending.
void AnkiSettingsViewModelTest::send_now_pings_and_sending_spans_the_pass() {
    Fixture f;
    QVERIFY(f.save());
    f.anki.responses["multi"] = {{"result", QJsonArray{QJsonObject{{"result", 5}}}}};
    f.anki.deferred_action = QStringLiteral("multi");
    const auto owner = niratan::viewmodels::AnkiQueueBackend::shared();
    QVERIFY(owner);
    AnkiSettingsViewModel model;
    model.open();
    QTRY_VERIFY_WITH_TIMEOUT(!model.busy(), 1500);
    owner->reachability().record({false, {}, "Connection refused", true});
    owner->queue().add(dated_note("first", 1.0));
    f.anki.requests.clear();
    QSignalSpy sending(&model, &AnkiSettingsViewModel::sendingChanged);
    QVERIFY(!model.sending());

    model.sendNow();
    QTRY_COMPARE_WITH_TIMEOUT(f.anki.actions(), (QStringList{"version", "multi"}), 3000);
    QVERIFY(model.sending());
    QCOMPARE(sending.size(), 1);

    model.sendNow();
    QTest::qWait(200);
    QCOMPARE(f.anki.actions(), (QStringList{"version", "multi"}));

    f.anki.release_response();
    QTRY_VERIFY_WITH_TIMEOUT(!model.sending(), 3000);
    QCOMPARE(sending.size(), 2);
    QCOMPARE(model.queued_count(), 0);
}

// The page checks the connection by itself when it opens and says nothing about
// a closed Anki; Connect and Send Now do, and an Anki that answers takes the
// message away.
void AnkiSettingsViewModelTest::only_an_asked_connection_reports_that_anki_is_absent() {
    Fixture f;
    QVERIFY(f.save());
    const auto port = f.anki.server.serverPort();
    f.anki.server.close();
    f.anki.responses["multi"] = {{"result", QJsonArray{QJsonObject{{"result", 5}}}}};
    const auto owner = niratan::viewmodels::AnkiQueueBackend::shared();
    owner->queue().add(dated_note("first", 1.0));
    const QString message =
        QStringLiteral("AnkiConnect is not connected. Please start Anki and try again.");
    AnkiSettingsViewModel model;
    model.open();
    QTRY_VERIFY_WITH_TIMEOUT(!model.busy(), 1500);
    QCOMPARE(model.connection_error(), QString());

    model.connectToAnki();
    QTRY_COMPARE_WITH_TIMEOUT(model.connection_error(), message, 1500);
    QVERIFY(model.error_message().isEmpty());

    model.open();
    QCOMPARE(model.connection_error(), QString());
    // Pressed while the page's own check is still under way.
    model.sendNow();
    QTRY_COMPARE_WITH_TIMEOUT(model.connection_error(), message, 1500);
    QCOMPARE(model.queued_count(), 1);

    QVERIFY(f.anki.server.listen(QHostAddress::LocalHost, port));
    model.sendNow();
    QTRY_VERIFY_WITH_TIMEOUT(model.connected(), 1500);
    QCOMPARE(model.connection_error(), QString());
    QTRY_COMPARE_WITH_TIMEOUT(model.queued_count(), 0, 3000);

    // An Anki that runs but refuses says why itself.
    f.anki.responses["version"] = {{"error", "valid api key must be provided"}};
    const QString refused =
        QStringLiteral("Anki refused the connection: valid api key must be provided");
    model.connectToAnki();
    QTRY_COMPARE_WITH_TIMEOUT(model.connection_error(), refused, 1500);
    model.fetchMetadata();
    QTRY_COMPARE_WITH_TIMEOUT(model.error_message(), refused, 1500);
}

// "Connected" is about the address and key it was found with.
void AnkiSettingsViewModelTest::a_new_address_or_key_ends_the_connection() {
    Fixture f;
    QVERIFY(f.save());
    AnkiSettingsViewModel model;
    model.open();
    QTRY_VERIFY_WITH_TIMEOUT(model.connected(), 1500);
    model.setApiKey(QStringLiteral("secret"));
    QVERIFY(!model.connected());
    model.connectToAnki();
    QTRY_VERIFY_WITH_TIMEOUT(model.connected(), 1500);
    model.setAddress(QStringLiteral("http://127.0.0.1:9"));
    QVERIFY(!model.connected());
    model.connectToAnki();
    QTRY_VERIFY_WITH_TIMEOUT(!model.connection_error().isEmpty(), 1500);
    QCOMPARE(f.saved().transport->url, std::optional<std::string>("http://127.0.0.1:9"));
}

QTEST_GUILESS_MAIN(AnkiSettingsViewModelTest)
#include "tst_anki_settings_view_model.moc"
