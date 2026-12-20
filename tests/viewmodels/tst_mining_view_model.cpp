// SPDX-License-Identifier: GPL-3.0-or-later
//
// PopupWebView.swift, PopupView.swift, AnkiMining.swift and AnkiManager.swift:
// exercise the host's commands through the view model and observe AnkiConnect
// traffic, replies and toast state without a real Anki instance.

#include "viewmodels/anki/mining_view_model.h"

#include <QFile>
#include <QCryptographicHash>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <filesystem>
#include <memory>

#include "anki_stub.h"
#include "data_root.h"
#include "models/dictionary/dictionary_config.h"
#include "services/anki/anki_config.h"
#include "services/anki/note_queue.h"
#include "services/profiles/profile_repository.h"
#include "viewmodels/anki/anki_queue_backend.h"
#include "services/storage/app_paths.h"
#include "../support/mining_bridge.h"
#include "../support/fake_ffmpeg.h"
#include "../support/file_io.h"

using niratan::anki::AnkiConfigStore;
using niratan::anki::AudioCompressionFormat;
using niratan::profiles::ProfileRepository;
using niratan::test::added_id;
using niratan::test::AnkiStub;
using niratan::test::fake_ffmpeg;
using niratan::test::mining_payload;
using niratan::test::recorded_arguments;
using niratan::test::TempDataRoot;
using niratan::test::value_after;
using niratan::viewmodels::MiningViewModel;

namespace {

const QString added_id_text = QStringLiteral("9007199254740993");
const QString expression = QString::fromUtf8("読む");

struct Fixture {
    TempDataRoot data;
    AnkiStub anki;
    ProfileRepository profiles{niratan::storage::data_root()};
    AnkiConfigStore config{niratan::storage::data_root(), profiles};

    Fixture() {
        auto& settings = config.settings();
        settings.selected_deck = "Reading";
        settings.selected_note_type = "Model";
        settings.available_note_types = {{"Model", {"Word"}}};
        settings.field_mappings = {{"Word", "{expression}"}};
        settings.transport->url = anki.url();
    }

    bool save() { return data.isValid() && anki.server.isListening() && config.save().ok; }
};

QVariantMap content() {
    return {{"expression", expression}, {"matched", expression}};
}

QJsonObject dictionary_entry(const QString& file_name, int order, const QString& category,
                             bool is_enabled = true) {
    return {{"fileName", file_name},
            {"isEnabled", is_enabled},
            {"order", order},
            {"category", category}};
}

QJsonObject dictionary_config(const QJsonArray& terms) {
    return {{"termDictionaries", terms},
            {"frequencyDictionaries", QJsonArray{}},
            {"pitchDictionaries", QJsonArray{}}};
}

bool write_dictionary_config(const std::filesystem::path& path, const QJsonObject& document) {
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) {
        return false;
    }
    QFile file(QString::fromStdString(path.string()));
    const QByteArray bytes = QJsonDocument(document).toJson(QJsonDocument::Compact);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

std::filesystem::path dictionary_config_path(const ProfileRepository& profiles,
                                             std::string_view profile_id) {
    const auto directory = profiles.profile_directory(profile_id);
    return directory ? *directory / "dictionary_config.json" : std::filesystem::path{};
}

using niratan::test::write_file;

QString sha1_hex(const QByteArray& bytes) {
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex());
}

QString deterministic_name(const QString& prefix, const QString& path, qint64 start_ms,
                           qint64 end_ms, const QString& tail) {
    return prefix + sha1_hex(path.toUtf8()) + "_" + QString::number(start_ms) + "-" +
        QString::number(end_ms) + tail;
}

QVariantMap video_context(const QString& path, const QString& title) {
    return {{"path", path},
            {"title", title},
            {"audioStreamIndex", 3},
            {"cueText", QString::fromUtf8("現在。")},
            {"cueStart", 3.0},
            {"cueEnd", 4.0},
            {"previousCueText", QString::fromUtf8("前。")},
            {"nextCueText", QString::fromUtf8("次。")},
            {"subtitleDelay", 0.0},
            {"duration", 30.0}};
}

// Answers screenshotRequested the way the video page does: write the still and
// report success or failure.
struct ScreenshotWriter {
    QByteArray bytes = QByteArray("frame");
    bool ok = true;
    QString path;
    int calls = 0;

    void attach(MiningViewModel& model) {
        QObject::connect(&model, &MiningViewModel::screenshotRequested, &model,
                         [this, &model](const QString& requested) {
                             ++calls;
                             path = requested;
                             if (ok) {
                                 write_file(requested, bytes);
                             }
                             model.screenshotFinished(ok);
                         });
    }
};

// Records screenshotRequested without answering, so the test decides when a
// pending capture may continue.
struct DeferredScreenshotWriter {
    QStringList paths;

    void attach(MiningViewModel& model) {
        QObject::connect(&model, &MiningViewModel::screenshotRequested, &model,
                         [this](const QString& path) { paths.append(path); });
    }
};

}  // namespace

class MiningViewModelTest : public QObject {
    Q_OBJECT

   private slots:
    void init() {
        qputenv("FAKE_OUTPUT", "clip-bytes");
        qputenv("FAKE_EXIT", "0");
    }

    // First, before any model of another test has created the shared backend.
    void a_reservation_without_a_backend_answers_its_original_host();
    void malformed_request_bodies_have_no_payload();
    void duplicate_lookup_returns_decimal_ids();
    void open_note_filters_ids_in_first_seen_order();
    void missing_deck_or_model_short_circuits_data();
    void missing_deck_or_model_short_circuits();
    void preflight_duplicate_uses_first_id_data();
    void preflight_duplicate_uses_first_id();
    void profile_change_during_preflight_aborts_add();
    void add_uses_host_context_and_preflights_once();
    void add_failure_replies_with_service_message_data();
    void add_failure_replies_with_service_message();
    void feedback_updates_toast_and_ignores_malformed_input();
    void newer_toast_restarts_the_dismissal_timer();
    void context_confirmation_publishes_decimal_note_command();
    void popup_options_come_from_anki_configuration();
    void add_uses_ordered_profile_term_dictionaries();
    void term_dictionaries_refresh_with_the_active_profile();
    void popup_options_defaults_match_the_anki_manager();
    void popup_options_track_each_profile_value();
    void popup_options_follow_the_active_profile();
    void video_screenshot_is_written_to_the_media_directory_data();
    void video_screenshot_is_written_to_the_media_directory();
    void video_audio_clip_is_exported_and_attached();
    void video_capture_needs_flags_data();
    void video_capture_needs_flags();
    void video_preflight_precedes_capture_data();
    void video_preflight_precedes_capture();
    void video_invalid_audio_range_fails_the_add();
    void video_screenshot_failure_fails_the_add();
    void video_audio_failure_fails_the_add();
    void video_capture_survives_context_changes_while_pending();
    void video_mines_queue_until_the_pending_screenshot_is_answered();
    void video_capture_falls_back_to_uploads();
    void video_direct_media_is_reused();
    void video_context_fields_use_the_title();
    void video_context_is_cleared_by_reader_context();
    void sasayaki_audio_is_requested_after_preflight();
    void sasayaki_audio_requests_the_settings_format();
    void sasayaki_audio_requires_a_cue();
    void sasayaki_audio_requires_the_mapping();
    void sasayaki_empty_answer_adds_without_audio();
    void sasayaki_requests_answer_in_order();
    void sasayaki_profile_change_during_request_fails();
    void sasayaki_cue_is_the_one_set_when_the_mine_started();
    void one_queue_serves_every_host_and_outlives_them();
    void a_queued_note_pings_and_goes_out_when_anki_answers();
    void a_ping_reply_of_any_kind_sends_and_an_unreachable_one_does_not();
    void start_without_queued_notes_sends_nothing();
    void start_with_a_queued_note_pings();
};

// PopupWebView.Coordinator.userContentController (async).
// Without a data root there is no backend. A reserved mine still belongs to
// the model that reserved it: the failed add and the cancellation answer that
// model, never the one the content reaches, so a host keeping the model for
// the mine lets it go.
void MiningViewModelTest::a_reservation_without_a_backend_answers_its_original_host() {
    TempDataRoot data;
    QVERIFY(data.isValid());
    qunsetenv("HOME");
    qunsetenv("XDG_DATA_HOME");
    MiningViewModel original;
    MiningViewModel dispatcher;
    QSignalSpy original_replies(&original, &MiningViewModel::replyReady);
    QSignalSpy dispatcher_replies(&dispatcher, &MiningViewModel::replyReady);

    dispatcher.mineReserved(original.reserveMine(41), 41, content());
    QCOMPARE(original_replies.size(), 1);
    QCOMPARE(original_replies.first().at(0).toInt(), 41);
    QCOMPARE(original_replies.first().at(1).toMap(),
             mining_payload("failed", "Unable to add card."));
    QCOMPARE(original.toast_status(), QStringLiteral("failed"));
    QCOMPARE(dispatcher_replies.size(), 0);

    auto owner = std::make_unique<QObject>();
    const int token = original.reserveMine(42, owner.get());
    dispatcher.cancelMine(token);
    QCOMPARE(original_replies.size(), 2);
    QCOMPARE(original_replies.last().at(0).toInt(), 42);
    QVERIFY(!original_replies.last().at(1).isValid());
    owner.reset();
    QTest::qWait(50);
    QCOMPARE(original_replies.size(), 2);
    QCOMPARE(dispatcher_replies.size(), 0);
}

void MiningViewModelTest::malformed_request_bodies_have_no_payload() {
    Fixture f;
    QVERIFY(f.save());
    MiningViewModel model;
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    QSignalSpy toasts(&model, &MiningViewModel::toastChanged);
    model.mineEntry(1, QVariantMap{{"expression", expression}, {"reading", 7}});
    model.duplicateCheck(2, QVariantMap{{"expression", expression}});

    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 2, 1200);
    for (const auto& reply : replies) {
        QVERIFY(!reply.at(1).isValid() || reply.at(1).isNull());
    }
    QSet<int> ids{replies.at(0).at(0).toInt(), replies.at(1).at(0).toInt()};
    QCOMPARE(ids, (QSet<int>{1, 2}));
    QCOMPARE(toasts.size(), 0);
    QVERIFY(f.anki.requests.isEmpty());
}

// AnkiManager.duplicateLookup(word:) and AnkiDuplicateLookupResult.webPayload.
void MiningViewModelTest::duplicate_lookup_returns_decimal_ids() {
    Fixture f;
    f.anki.responses["canAddNotesWithErrorDetail"] = {
        {"result", QJsonArray{QJsonObject{{"canAdd", false}}}}};
    QVERIFY(f.save());
    MiningViewModel model;
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.duplicateCheck(17, expression);

    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 1500);
    QCOMPARE(replies.first().at(0).toInt(), 17);
    const QJsonObject expected{{"isDuplicate", true}, {"noteIDs", QJsonArray{added_id_text, "37"}}};
    QCOMPARE(QJsonValue::fromVariant(replies.first().at(1)).toObject(), expected);
    QCOMPARE(f.anki.actions(), (QStringList{"canAddNotesWithErrorDetail", "findNotes"}));
    QCOMPARE(f.anki.params("findNotes").value("query").toString(),
             QStringLiteral("\"note:Model\" \"word:") + expression + QStringLiteral("\""));
    const auto notes = f.anki.params("canAddNotesWithErrorDetail").value("notes").toArray();
    QCOMPARE(notes.size(), 1);
    QCOMPARE(notes.at(0).toObject().value("fields").toObject(),
             (QJsonObject{{"Word", expression}}));
}

// PopupWebView.Coordinator.userContentController and AnkiManager.openNotesInAnki.
void MiningViewModelTest::open_note_filters_ids_in_first_seen_order() {
    Fixture f;
    QVERIFY(f.save());
    MiningViewModel model;
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.openAnkiNote(QStringLiteral("9"));
    model.openAnkiNote(QVariantList{QStringLiteral("42"), 7});
    model.openAnkiNote(QStringList{"junk", "0", "-1"});
    model.openAnkiNote(QStringList{"0037", "junk", added_id_text, "37", "-1", "+12", " 7", "0",
                                   "9223372036854775808", "0x10"});

    QTRY_COMPARE_WITH_TIMEOUT(f.anki.actions(), QStringList{"guiBrowse"}, 1500);
    QCOMPARE(f.anki.params("guiBrowse"), (QJsonObject{{"query", "nid:37,9007199254740993,12"}}));
    QTest::qWait(100);
    QCOMPARE(f.anki.actions(), QStringList{"guiBrowse"});
    QCOMPARE(replies.size(), 0);
}

// preflightAnkiMining, AnkiMiningResult.webPayload and PopupView.onMine.
void MiningViewModelTest::missing_deck_or_model_short_circuits_data() {
    QTest::addColumn<bool>("missingDeck");
    QTest::newRow("missing deck") << true;
    QTest::newRow("missing model") << false;
}

void MiningViewModelTest::missing_deck_or_model_short_circuits() {
    QFETCH(bool, missingDeck);
    Fixture f;
    auto& settings = f.config.settings();
    (missingDeck ? settings.selected_deck : settings.selected_note_type).reset();
    QVERIFY(f.save());
    MiningViewModel model;
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    QString status_at_reply;
    connect(&model, &MiningViewModel::replyReady, &model,
            [&] { status_at_reply = model.toast_status(); });
    model.mineEntry(8, content());

    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 1200);
    QCOMPARE(replies.first().at(0).toInt(), 8);
    QCOMPARE(replies.first().at(1).toMap(),
             mining_payload("failed", "Configure Anki deck and model first."));
    QCOMPARE(status_at_reply, QStringLiteral("failed"));
    QVERIFY(f.anki.requests.isEmpty());
}

// preflightAnkiMining/configured empty strings and absent expression.
void MiningViewModelTest::preflight_duplicate_uses_first_id_data() {
    QTest::addColumn<bool>("withIds");
    QTest::newRow("first ID") << true;
    QTest::newRow("no IDs") << false;
}

void MiningViewModelTest::preflight_duplicate_uses_first_id() {
    QFETCH(bool, withIds);
    Fixture f;
    f.config.settings().selected_deck = "";
    f.config.settings().selected_note_type = "";
    f.config.settings().available_note_types = {{"", {"Word"}}};
    f.anki.responses["canAddNotesWithErrorDetail"] = {
        {"result", QJsonArray{QJsonObject{{"canAdd", false}}}}};
    if (!withIds) {
        f.anki.responses["findNotes"] = {{"result", QJsonArray{}}};
    }
    QVERIFY(f.save());
    MiningViewModel model;
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.mineEntry(9, QVariantMap{{"extra", QStringLiteral("accepted")}});

    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 1500);
    QCOMPARE(replies.first().at(1).toMap(),
             mining_payload("duplicate", "Already exists in Anki.", withIds ? added_id_text : ""));
    QCOMPARE(f.anki.actions(), (QStringList{"canAddNotesWithErrorDetail", "findNotes"}));
    const auto notes = f.anki.params("canAddNotesWithErrorDetail").value("notes").toArray();
    QCOMPARE(notes.size(), 1);
    auto note = notes.at(0).toObject();
    QCOMPARE(note.value("fields").toObject(), (QJsonObject{{"Word", "Entry"}}));
    QCOMPARE(note.value("deckName"), QJsonValue(""));
    QCOMPARE(note.value("modelName"), QJsonValue(""));
}

// PopupView.mineEntry and preflightAnkiMining recheck the captured profile.
void MiningViewModelTest::profile_change_during_preflight_aborts_add() {
    Fixture f;
    QVERIFY(f.save());
    const auto other = f.profiles.create_profile(
        "Other", niratan::profiles::ContentLanguage::japanese, f.profiles.active_profile().id);
    QVERIFY(other.profile.has_value());
    f.anki.deferred_action = "canAddNotesWithErrorDetail";
    MiningViewModel model;
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.mineEntry(3, content());
    QTRY_VERIFY_WITH_TIMEOUT(f.anki.deferred_socket, 1500);
    QVERIFY(!f.profiles.set_active_profile(other.profile->id).has_value());
    f.anki.release_response();

    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 1500);
    QCOMPARE(replies.first().at(1).toMap(),
             mining_payload("failed", "The active Profile changed. Try adding the card again."));
    QCOMPARE(f.anki.actions(), QStringList{"canAddNotesWithErrorDetail"});
}

// PopupView.mineEntry/onMine, mineAnkiEntry and webPayload.
void MiningViewModelTest::add_uses_host_context_and_preflights_once() {
    Fixture f;
    f.config.settings().field_mappings = {{"Word", "{expression}"},
                                          {"Selection", "{popup-selection-text}"},
                                          {"Sentence", "{sentence}"},
                                          {"Book", "{document-title}"},
                                          {"Cover text", "Cover={book-cover}"},
                                          {"Cover image", "{book-cover}"}};
    QVERIFY(f.save());
    const auto other = f.profiles.create_profile(
        "Other", niratan::profiles::ContentLanguage::japanese, std::nullopt);
    QVERIFY(other.profile.has_value());
    f.anki.deferred_action = "getMediaDirPath";
    const auto cover_path = f.data.path() + "/cover.png";
    {
        QFile cover(cover_path);
        QVERIFY(cover.open(QIODevice::WriteOnly));
        QCOMPARE(cover.write("cover"), 5);
    }
    MiningViewModel model;
    model.setContext(expression + QString::fromUtf8("。"), "Book", "http://localhost/cover.png",
                     cover_path);
    const QVariantMap pending = mining_payload("pending", QString::fromUtf8("Preparing card…"));
    model.miningFeedback(pending);
    QCOMPARE(model.toast_status(), QStringLiteral("pending"));

    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    QVariantMap toast_at_reply;
    connect(&model, &MiningViewModel::replyReady, &model, [&] {
        toast_at_reply =
            mining_payload(model.toast_status(), model.toast_message(), model.toast_note_id());
    });
    auto body = content();
    body.insert("popupSelectionText", QString::fromUtf8("選択"));
    model.mineEntry(4, body);
    QTRY_VERIFY_WITH_TIMEOUT(f.anki.deferred_socket, 1500);
    QVERIFY(!f.profiles.set_active_profile(other.profile->id).has_value());
    f.anki.release_response();

    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 1500);
    const auto expected = mining_payload("added", "Added to Anki.", added_id_text);
    QCOMPARE(replies.first().at(0).toInt(), 4);
    QCOMPARE(replies.first().at(1).toMap(), expected);
    QCOMPARE(toast_at_reply, expected);
    QCOMPARE(f.anki.actions(),
             (QStringList{"canAddNotesWithErrorDetail", "getMediaDirPath", "addNote"}));
    const auto note = f.anki.params("addNote").value("note").toObject();
    const auto fields = note.value("fields").toObject();
    QCOMPARE(note.value("deckName").toString(), QStringLiteral("Reading"));
    QCOMPARE(fields.value("Word").toString(), expression);
    QCOMPARE(fields.value("Selection").toString(), QString::fromUtf8("選択"));
    QCOMPARE(fields.value("Sentence").toString(), "<b>" + expression + QString::fromUtf8("</b>。"));
    QCOMPARE(fields.value("Book").toString(), QStringLiteral("Book"));
    QCOMPARE(fields.value("Cover text").toString(),
             QStringLiteral("Cover=http://localhost/cover.png"));
    const auto picture = note.value("picture").toArray();
    QCOMPARE(picture.size(), 1);
    QCOMPARE(picture.at(0).toObject().value("data").toString(), QStringLiteral("Y292ZXI="));
    QCOMPARE(picture.at(0).toObject().value("fields").toArray(), QJsonArray{"Cover image"});
}

// mineAnkiEntry and AnkiManager.addNoteAnkiConnect; allowDupes bypasses lookup.
void MiningViewModelTest::add_failure_replies_with_service_message_data() {
    QTest::addColumn<QJsonObject>("response");
    QTest::addColumn<QString>("message");
    QTest::newRow("AnkiConnect error")
        << QJsonObject{{"error", "deck is unavailable"}} << QStringLiteral("deck is unavailable");
    QTest::newRow("no note ID") << QJsonObject{{"result", QJsonValue::Null}}
                                << QStringLiteral("AnkiConnect did not return the added note ID.");
}

void MiningViewModelTest::add_failure_replies_with_service_message() {
    QFETCH(QJsonObject, response);
    QFETCH(QString, message);
    Fixture f;
    f.config.settings().allow_dupes = true;
    f.anki.responses["addNote"] = response;
    QVERIFY(f.save());
    MiningViewModel model;
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.mineEntry(5, content());

    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 1500);
    QCOMPARE(replies.first().at(1).toMap(), mining_payload("failed", message));
    QCOMPARE(model.toast_status(), QStringLiteral("failed"));
    QCOMPARE(model.toast_message(), message);
    QVERIFY(model.toast_note_id().isEmpty());
    QCOMPARE(f.anki.actions(), QStringList{"addNote"});
}

// PopupWebView.Coordinator.userContentController, PopupView.onMiningFeedback.
void MiningViewModelTest::feedback_updates_toast_and_ignores_malformed_input() {
    TempDataRoot data;
    QVERIFY(data.isValid());
    MiningViewModel model;
    QSignalSpy toasts(&model, &MiningViewModel::toastChanged);
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.miningFeedback(QStringLiteral("added"));
    model.miningFeedback(QVariantMap{{"status", QStringLiteral("unknown")}});
    model.miningFeedback(QVariantMap{{"status", QStringLiteral("added")}, {"message", 7}});
    QCOMPARE(toasts.size(), 0);

    const auto preparing = QString::fromUtf8("Preparing card…");
    model.miningFeedback(mining_payload("pending", preparing));
    QCOMPARE(model.toast_status(), QStringLiteral("pending"));
    QCOMPARE(model.toast_message(), preparing);
    QCOMPARE(toasts.size(), 1);

    model.miningFeedback(QVariantMap{{"status", QStringLiteral("duplicate")},
                                     {"noteID", QStringLiteral("+09007199254740993")}});
    QCOMPARE(model.toast_status(), QStringLiteral("duplicate"));
    QVERIFY(model.toast_message().isEmpty());
    QCOMPARE(model.toast_note_id(), added_id_text);

    const auto failure = QStringLiteral("Unable to prepare the card: Unknown error");
    model.miningFeedback(mining_payload("failed", failure, "9223372036854775808"));
    QCOMPARE(model.toast_status(), QStringLiteral("failed"));
    QCOMPARE(model.toast_message(), failure);
    QVERIFY(model.toast_note_id().isEmpty());
    QCOMPARE(toasts.size(), 3);
    QCOMPARE(replies.size(), 0);
}

// PopupView.showMiningToast cancels the earlier 2.2-second dismissal.
void MiningViewModelTest::newer_toast_restarts_the_dismissal_timer() {
    TempDataRoot data;
    QVERIFY(data.isValid());
    MiningViewModel model;
    model.miningFeedback(mining_payload("pending", QString::fromUtf8("Preparing card…")));
    QCOMPARE(model.toast_status(), QStringLiteral("pending"));
    QTest::qWait(1400);
    model.miningFeedback(mining_payload("added", "Added to Anki.", added_id_text));
    QTest::qWait(1050);
    QCOMPARE(model.toast_status(), QStringLiteral("added"));
    QCOMPARE(model.toast_note_id(), added_id_text);
    QTRY_VERIFY_WITH_TIMEOUT(model.toast_status().isEmpty(), 2000);
}

// PopupView.showAnkiNoteButton and PopupWebView.updateUIView.
void MiningViewModelTest::context_confirmation_publishes_decimal_note_command() {
    TempDataRoot data;
    QVERIFY(data.isValid());
    MiningViewModel model;
    QSignalSpy commands(&model, &MiningViewModel::ankiNoteButtonRequested);
    model.show_anki_note_button(2, added_id);
    model.show_anki_note_button(2, added_id);
    QCOMPARE(commands.size(), 2);
    for (const auto& command : commands) {
        QCOMPARE(command.at(0).toInt(), 2);
        QCOMPARE(command.at(1).toString(), added_id_text);
    }
}

// PopupView.buildContent, AnkiManager.needsAudio/useAnkiConnect,
// and popup.js applyAnkiDuplicateLookup/miningContent use these globals.
void MiningViewModelTest::popup_options_come_from_anki_configuration() {
    Fixture f;
    auto& settings = f.config.settings();
    settings.allow_dupes = true;
    settings.embed_media = true;
    settings.compact_glossaries = true;
    settings.field_mappings["Audio"] = "{audio}";
    QVERIFY(f.save());
    MiningViewModel model;
    const auto options = model.popupMiningOptions();
    for (const auto& key :
         {"needsAudio", "allowDupes", "useAnkiConnect", "embedMedia", "compactGlossariesAnki"}) {
        QCOMPARE(options.value(key), QVariant(true));
    }
}

// DictionaryManager.collectDictionaries,
// AnkiManager.categoryGlossary and MiningAttempt.dictionaries.
void MiningViewModelTest::add_uses_ordered_profile_term_dictionaries() {
    Fixture f;
    f.config.settings().allow_dupes = true;
    f.config.settings().field_mappings = {{"Word", "{expression}"},
                                          {"Definition", "{monolingual-definition}"}};
    QVERIFY(f.save());

    std::error_code error;
    for (const char* name : {"A", "B", "C"}) {
        const auto directory =
            niratan::storage::dictionary_type_directory(niratan::dictionary::DictionaryType::term) /
            name;
        std::filesystem::create_directories(directory, error);
        QVERIFY(!error);
        const QJsonObject index{
            {"title", QString::fromUtf8(name)},
            {"format", 3},
            {"revision", "1"},
            {"isUpdatable", false},
            {"indexUrl", ""},
            {"downloadUrl", ""},
        };
        QFile index_file(QString::fromStdString((directory / "index.json").string()));
        QVERIFY(index_file.open(QIODevice::WriteOnly));
        const QByteArray bytes = QJsonDocument(index).toJson(QJsonDocument::Compact);
        QVERIFY(index_file.write(bytes) == bytes.size());
    }
    const auto config = dictionary_config(QJsonArray{
        dictionary_entry("C", 1, "monolingual", false),
        dictionary_entry("B", 2, "monolingual"),
        dictionary_entry("A", 3, "bilingual"),
    });
    QVERIFY(write_dictionary_config(
        dictionary_config_path(f.profiles, f.profiles.active_profile().id), config));

    MiningViewModel model;
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    QVariantMap body = content();
    body.insert("singleGlossaries",
                QString::fromStdString(R"({"A":"alpha","B":"beta","C":"gamma"})"));
    model.mineEntry(11, body);

    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 1500);
    QCOMPARE(replies.first().at(1).toMap(),
             mining_payload("added", "Added to Anki.", added_id_text));
    QCOMPARE(f.anki.actions(), QStringList{"addNote"});
    const auto note = f.anki.params("addNote").value("note").toObject();
    const auto fields = note.value("fields").toObject();
    QCOMPARE(fields.value("Word").toString(), expression);
    QCOMPARE(fields.value("Definition").toString(), QStringLiteral("gamma"));
}

// activateProfile and the per-profile dictionary_config.json; the list
// is read again before the next add.
void MiningViewModelTest::term_dictionaries_refresh_with_the_active_profile() {
    Fixture f;
    f.config.settings().allow_dupes = true;
    f.config.settings().field_mappings = {{"Word", "{expression}"},
                                          {"Definition", "{monolingual-definition}"}};
    QVERIFY(f.save());

    const std::string default_id = f.profiles.active_profile().id;
    const auto other = f.profiles.create_profile(
        "Other", niratan::profiles::ContentLanguage::japanese, default_id);
    QVERIFY(other.profile.has_value());
    f.config.activate_profile(other.profile->id);
    QVERIFY(f.save());
    QVERIFY(!f.profiles.set_active_profile(default_id).has_value());

    std::error_code error;
    for (const char* name : {"A", "B", "C"}) {
        const auto directory =
            niratan::storage::dictionary_type_directory(niratan::dictionary::DictionaryType::term) /
            name;
        std::filesystem::create_directories(directory, error);
        QVERIFY(!error);
        const QJsonObject index{
            {"title", QString::fromUtf8(name)},
            {"format", 3},
            {"revision", "1"},
            {"isUpdatable", false},
            {"indexUrl", ""},
            {"downloadUrl", ""},
        };
        QFile index_file(QString::fromStdString((directory / "index.json").string()));
        QVERIFY(index_file.open(QIODevice::WriteOnly));
        const QByteArray bytes = QJsonDocument(index).toJson(QJsonDocument::Compact);
        QVERIFY(index_file.write(bytes) == bytes.size());
    }
    QVERIFY(write_dictionary_config(dictionary_config_path(f.profiles, default_id),
                                    dictionary_config(QJsonArray{
                                        dictionary_entry("A", 0, "monolingual"),
                                    })));
    QVERIFY(write_dictionary_config(dictionary_config_path(f.profiles, other.profile->id),
                                    dictionary_config(QJsonArray{
                                        dictionary_entry("C", 0, "monolingual"),
                                    })));

    MiningViewModel model;
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    QVariantMap body = content();
    body.insert("singleGlossaries",
                QString::fromStdString(R"({"A":"alpha","B":"beta","C":"gamma"})"));
    model.mineEntry(12, body);
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 1500);
    QCOMPARE(f.anki.params("addNote")
                 .value("note")
                 .toObject()
                 .value("fields")
                 .toObject()
                 .value("Definition")
                 .toString(),
             QStringLiteral("alpha"));

    QVERIFY(write_dictionary_config(dictionary_config_path(f.profiles, default_id),
                                    dictionary_config(QJsonArray{
                                        dictionary_entry("B", 0, "monolingual"),
                                    })));
    f.anki.requests.clear();
    replies.clear();
    model.mineEntry(14, body);
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 1500);
    QCOMPARE(f.anki.params("addNote")
                 .value("note")
                 .toObject()
                 .value("fields")
                 .toObject()
                 .value("Definition")
                 .toString(),
             QStringLiteral("beta"));

    QVERIFY(!f.profiles.set_active_profile(other.profile->id).has_value());
    f.anki.requests.clear();
    replies.clear();
    model.mineEntry(13, body);
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 1500);
    QCOMPARE(f.anki.params("addNote")
                 .value("note")
                 .toObject()
                 .value("fields")
                 .toObject()
                 .value("Definition")
                 .toString(),
             QStringLiteral("gamma"));
}

// AnkiManager's defaults when no Anki configuration was saved.
void MiningViewModelTest::popup_options_defaults_match_the_anki_manager() {
    TempDataRoot data;
    QVERIFY(data.isValid());
    MiningViewModel model;

    const auto options = model.popupMiningOptions();
    QCOMPARE(options.value("needsAudio"), QVariant(false));
    QCOMPARE(options.value("allowDupes"), QVariant(false));
    QCOMPARE(options.value("useAnkiConnect"), QVariant(true));
    QCOMPARE(options.value("embedMedia"), QVariant(false));
    QCOMPARE(options.value("compactGlossariesAnki"), QVariant(false));
}

// Each global follows its own source; {sasayaki-audio} is not audio.
void MiningViewModelTest::popup_options_track_each_profile_value() {
    Fixture f;
    auto& settings = f.config.settings();
    settings.allow_dupes = true;
    settings.embed_media = true;
    settings.compact_glossaries = true;
    settings.field_mappings = {{"Audio", "{sasayaki-audio}"}};
    QVERIFY(f.save());
    MiningViewModel model;

    const auto options = model.popupMiningOptions();
    QCOMPARE(options.value("needsAudio"), QVariant(false));
    QCOMPARE(options.value("allowDupes"), QVariant(true));
    QCOMPARE(options.value("useAnkiConnect"), QVariant(true));
    QCOMPARE(options.value("embedMedia"), QVariant(true));
    QCOMPARE(options.value("compactGlossariesAnki"), QVariant(true));
}

// activateProfile reloads the profile before popupMiningOptions computes
// the globals; a page never keeps the previous profile's values.
void MiningViewModelTest::popup_options_follow_the_active_profile() {
    Fixture f;
    auto& settings = f.config.settings();
    settings.allow_dupes = true;
    settings.embed_media = true;
    settings.compact_glossaries = true;
    settings.field_mappings = {{"Audio", "{audio}"}};
    QVERIFY(f.save());

    const auto other = f.profiles.create_profile(
        "Other", niratan::profiles::ContentLanguage::japanese, f.profiles.active_profile().id);
    QVERIFY(other.profile.has_value());
    f.config.activate_profile(other.profile->id);
    auto& other_settings = f.config.settings();
    other_settings.allow_dupes = false;
    other_settings.embed_media = false;
    other_settings.compact_glossaries = false;
    other_settings.field_mappings = {{"Word", "{expression}"}};
    QVERIFY(f.save());
    QVERIFY(!f.profiles.set_active_profile(other.profile->id).has_value());

    MiningViewModel model;
    const auto options = model.popupMiningOptions();
    QCOMPARE(options.value("needsAudio"), QVariant(false));
    QCOMPARE(options.value("allowDupes"), QVariant(false));
    QCOMPARE(options.value("useAnkiConnect"), QVariant(true));
    QCOMPARE(options.value("embedMedia"), QVariant(false));
    QCOMPARE(options.value("compactGlossariesAnki"), QVariant(false));
}

void MiningViewModelTest::video_screenshot_is_written_to_the_media_directory_data() {
    QTest::addColumn<bool>("compress");
    QTest::addColumn<int>("format");
    QTest::addColumn<QString>("suffix");
    QTest::newRow("compressed jpeg")
        << true << int(niratan::anki::ImageCompressionFormat::jpeg) << ".jpg";
    QTest::newRow("compressed avif")
        << true << int(niratan::anki::ImageCompressionFormat::avif) << ".jpg";
    QTest::newRow("uncompressed") << false << int(niratan::anki::ImageCompressionFormat::jpeg)
                                  << ".png";
}

void MiningViewModelTest::video_screenshot_is_written_to_the_media_directory() {
    QFETCH(bool, compress);
    QFETCH(int, format);
    QFETCH(QString, suffix);
    Fixture f;
    QTemporaryDir media;
    QVERIFY(media.isValid());
    f.anki.responses["getMediaDirPath"] = {{"result", media.path()}};
    auto& settings = f.config.settings();
    settings.compress_images = compress;
    settings.image_compression_format = static_cast<niratan::anki::ImageCompressionFormat>(format);
    settings.field_mappings = {{"Word", "{expression}"}, {"Frame", "{video-screenshot}"}};
    QVERIFY(f.save());

    MiningViewModel model;
    ScreenshotWriter writer;
    writer.attach(model);
    const QString path = f.data.path() + QStringLiteral("/Show 01.mkv");
    model.setVideoContext(video_context(path, QStringLiteral("Episode 1")));
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.mineEntry(21, content());
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 5000);
    QCOMPARE(replies.first().at(1).toMap(),
             mining_payload("added", "Added to Anki.", added_id_text));
    QCOMPARE(writer.calls, 1);
    QVERIFY(writer.path.endsWith(suffix));
    const auto expected = deterministic_name("hoshi_video_frame_", path, 3000, 4000, suffix);
    QVERIFY(QFileInfo::exists(media.filePath(expected)));
    QVERIFY(!QFileInfo::exists(writer.path));
    const auto fields =
        f.anki.params("addNote").value("note").toObject().value("fields").toObject();
    QCOMPARE(fields.value("Frame").toString(), QStringLiteral("<img src=\"%1\">").arg(expected));
    QCOMPARE(f.anki.actions().count("getMediaDirPath"), 1);
}

void MiningViewModelTest::video_audio_clip_is_exported_and_attached() {
    Fixture f;
    QTemporaryDir media;
    QVERIFY(media.isValid());
    f.anki.responses["getMediaDirPath"] = {{"result", media.path()}};
    const QString args_file = f.data.path() + QStringLiteral("/args.txt");
    qputenv("ARGS_FILE", args_file.toUtf8());
    auto& settings = f.config.settings();
    settings.field_mappings = {{"Word", "{expression}"}, {"Clip", "{video-audio-clip}"}};
    settings.audio_compression_format = niratan::anki::AudioCompressionFormat::mp3;
    settings.audio_compression_bitrate_kbps = 96;
    QVERIFY(f.save());

    MiningViewModel model;
    model.set_ffmpeg_path(fake_ffmpeg(f.data.path()));
    const QString path = f.data.path() + QStringLiteral("/Show 01.mkv");
    model.setVideoContext(video_context(path, QStringLiteral("Episode 1")));
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.mineEntry(22, content());
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 5000);
    QCOMPARE(replies.first().at(1).toMap(),
             mining_payload("added", "Added to Anki.", added_id_text));
    const auto expected = deterministic_name("hoshi_video_audio_", path, 2880, 4120, "_96k.mp3");
    QVERIFY(QFileInfo::exists(media.filePath(expected)));
    const auto arguments = recorded_arguments(args_file);
    QCOMPARE(value_after(arguments, QStringLiteral("-ss")), QStringLiteral("2.880000"));
    QCOMPARE(value_after(arguments, QStringLiteral("-t")), QStringLiteral("1.240000"));
    QCOMPARE(value_after(arguments, QStringLiteral("-map")), QStringLiteral("0:3"));
    QCOMPARE(value_after(arguments, QStringLiteral("-c:a")), QStringLiteral("libmp3lame"));
    QCOMPARE(value_after(arguments, QStringLiteral("-b:a")), QStringLiteral("96k"));
    QVERIFY(arguments.last().endsWith(QStringLiteral(".mp3")));
    const auto fields =
        f.anki.params("addNote").value("note").toObject().value("fields").toObject();
    QCOMPARE(fields.value("Clip").toString(), QStringLiteral("[sound:%1]").arg(expected));
    QCOMPARE(f.anki.actions().count("getMediaDirPath"), 1);
}

void MiningViewModelTest::video_capture_needs_flags_data() {
    QTest::addColumn<QString>("mapping");
    QTest::newRow("screenshot") << "screenshot";
    QTest::newRow("audio") << "audio";
    QTest::newRow("neither") << "neither";
}

void MiningViewModelTest::video_capture_needs_flags() {
    QFETCH(QString, mapping);
    Fixture f;
    QTemporaryDir media;
    QVERIFY(media.isValid());
    f.anki.responses["getMediaDirPath"] = {{"result", media.path()}};
    const QString args_file = f.data.path() + QStringLiteral("/args.txt");
    qputenv("ARGS_FILE", args_file.toUtf8());
    auto& settings = f.config.settings();
    settings.field_mappings = {{"Word", "{expression}"}};
    if (mapping == "screenshot") {
        settings.field_mappings["Frame"] = "{video-screenshot}";
    } else if (mapping == "audio") {
        settings.field_mappings["Clip"] = "{video-audio-clip}";
    }
    QVERIFY(f.save());

    MiningViewModel model;
    model.set_ffmpeg_path(fake_ffmpeg(f.data.path()));
    ScreenshotWriter writer;
    writer.attach(model);
    const QString path = f.data.path() + QStringLiteral("/Show 01.mkv");
    model.setVideoContext(video_context(path, QStringLiteral("Episode 1")));
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.mineEntry(23, content());
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 5000);
    QCOMPARE(replies.first().at(1).toMap(),
             mining_payload("added", "Added to Anki.", added_id_text));
    QCOMPARE(writer.calls, mapping == "screenshot" ? 1 : 0);
    QCOMPARE(QFileInfo::exists(args_file), mapping == "audio");
    QCOMPARE(f.anki.actions().count("getMediaDirPath"), mapping == "neither" ? 0 : 1);
}

void MiningViewModelTest::video_preflight_precedes_capture_data() {
    QTest::addColumn<QString>("verdict");
    QTest::newRow("duplicate") << "duplicate";
    QTest::newRow("missing-deck") << "missing-deck";
}

void MiningViewModelTest::video_preflight_precedes_capture() {
    QFETCH(QString, verdict);
    Fixture f;
    QTemporaryDir media;
    QVERIFY(media.isValid());
    f.anki.responses["getMediaDirPath"] = {{"result", media.path()}};
    auto& settings = f.config.settings();
    settings.field_mappings = {{"Word", "{expression}"}, {"Frame", "{video-screenshot}"}};
    if (verdict == "duplicate") {
        f.anki.responses["canAddNotesWithErrorDetail"] = {
            {"result", QJsonArray{QJsonObject{{"canAdd", false}}}}};
    } else {
        settings.selected_deck.reset();
    }
    QVERIFY(f.save());

    MiningViewModel model;
    ScreenshotWriter writer;
    writer.attach(model);
    const QString path = f.data.path() + QStringLiteral("/Show 01.mkv");
    model.setVideoContext(video_context(path, QStringLiteral("Episode 1")));
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.mineEntry(24, content());
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 5000);
    QCOMPARE(replies.first().at(1).toMap(),
             verdict == "duplicate"
                 ? mining_payload("duplicate", "Already exists in Anki.", added_id_text)
                 : mining_payload("failed", "Configure Anki deck and model first."));
    QCOMPARE(writer.calls, 0);
    QCOMPARE(f.anki.actions().count("getMediaDirPath"), 0);

    // A passing preflight reaches the capture.
    f.anki.responses["canAddNotesWithErrorDetail"] = {
        {"result", QJsonArray{QJsonObject{{"canAdd", true}}}}};
    if (verdict != "duplicate") {
        settings.selected_deck = "Reading";
    }
    QVERIFY(f.save());
    f.anki.requests.clear();
    replies.clear();
    writer.calls = 0;
    model.mineEntry(25, content());
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 5000);
    QCOMPARE(replies.first().at(1).toMap(),
             mining_payload("added", "Added to Anki.", added_id_text));
    QCOMPARE(writer.calls, 1);
}

void MiningViewModelTest::video_invalid_audio_range_fails_the_add() {
    Fixture f;
    QTemporaryDir media;
    QVERIFY(media.isValid());
    f.anki.responses["getMediaDirPath"] = {{"result", media.path()}};
    const QString args_file = f.data.path() + QStringLiteral("/args.txt");
    qputenv("ARGS_FILE", args_file.toUtf8());
    auto& settings = f.config.settings();
    settings.field_mappings = {{"Word", "{expression}"}, {"Clip", "{video-audio-clip}"}};
    QVERIFY(f.save());

    MiningViewModel model;
    model.set_ffmpeg_path(fake_ffmpeg(f.data.path()));
    const QString path = f.data.path() + QStringLiteral("/Show 01.mkv");
    auto context = video_context(path, QStringLiteral("Episode 1"));
    context.insert("duration", 2.5);
    model.setVideoContext(context);
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.mineEntry(26, content());
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 5000);
    QCOMPARE(replies.first().at(1).toMap(),
             mining_payload("failed", "Unable to capture the subtitle audio clip."));
    QCOMPARE(f.anki.actions().count("getMediaDirPath"), 1);
    QVERIFY(!f.anki.actions().contains("addNote"));
    QVERIFY(!QFileInfo::exists(args_file));

    // A range that survives the padding exports as usual.
    replies.clear();
    f.anki.requests.clear();
    model.setVideoContext(video_context(path, QStringLiteral("Episode 1")));
    model.mineEntry(27, content());
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 5000);
    QCOMPARE(replies.first().at(1).toMap(),
             mining_payload("added", "Added to Anki.", added_id_text));
    QVERIFY(QFileInfo::exists(args_file));
}

void MiningViewModelTest::video_screenshot_failure_fails_the_add() {
    Fixture f;
    QTemporaryDir media;
    QVERIFY(media.isValid());
    f.anki.responses["getMediaDirPath"] = {{"result", media.path()}};
    auto& settings = f.config.settings();
    settings.field_mappings = {{"Word", "{expression}"}, {"Frame", "{video-screenshot}"}};
    QVERIFY(f.save());

    MiningViewModel model;
    ScreenshotWriter writer;
    writer.ok = false;
    writer.attach(model);
    const QString path = f.data.path() + QStringLiteral("/Show 01.mkv");
    model.setVideoContext(video_context(path, QStringLiteral("Episode 1")));
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.mineEntry(28, content());
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 5000);
    QCOMPARE(replies.first().at(1).toMap(),
             mining_payload("failed", "Unable to capture the video screenshot."));
    QCOMPARE(writer.calls, 1);
    QVERIFY(!f.anki.actions().contains("addNote"));

    writer.ok = true;
    replies.clear();
    f.anki.requests.clear();
    model.mineEntry(29, content());
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 5000);
    QCOMPARE(replies.first().at(1).toMap(),
             mining_payload("added", "Added to Anki.", added_id_text));
    QCOMPARE(writer.calls, 2);
}

// mpv writes the still asynchronously, so the page answers a while after the
// request. Meanwhile the next cue sets a new video context and closing the
// popup clears it; the capture already owns its request and must still finish
// the add it started.
void MiningViewModelTest::video_capture_survives_context_changes_while_pending() {
    Fixture f;
    QTemporaryDir media;
    QVERIFY(media.isValid());
    f.anki.responses["getMediaDirPath"] = {{"result", media.path()}};
    auto& settings = f.config.settings();
    settings.field_mappings = {{"Word", "{expression}"}, {"Frame", "{video-screenshot}"}};
    QVERIFY(f.save());

    MiningViewModel model;
    QString requested;
    QObject::connect(&model, &MiningViewModel::screenshotRequested, &model,
                     [&requested](const QString& path) { requested = path; });
    const QString path = f.data.path() + QStringLiteral("/Show 01.mkv");
    model.setVideoContext(video_context(path, QStringLiteral("Episode 1")));
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.mineEntry(30, content());
    QTRY_VERIFY_WITH_TIMEOUT(!requested.isEmpty(), 5000);

    model.setVideoContext(video_context(path, QStringLiteral("Episode 1")));
    model.clearVideoContext();
    QVERIFY(write_file(requested, QByteArray("frame")));
    model.screenshotFinished(true);

    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 5000);
    QCOMPARE(replies.first().at(1).toMap(),
             mining_payload("added", "Added to Anki.", added_id_text));
}

// PopupView.mineEntry runs one independent task per call, and
// VideoMiningCoordinator.context takes a fresh capture for each of them. The
// port answers one screenshot per model, so a second video mine waits for the
// pending capture instead of replacing it.
void MiningViewModelTest::video_mines_queue_until_the_pending_screenshot_is_answered() {
    Fixture f;
    QTemporaryDir media;
    QVERIFY(media.isValid());
    f.anki.responses["getMediaDirPath"] = {{"result", media.path()}};
    auto& settings = f.config.settings();
    settings.field_mappings = {{"Word", "{expression}"}, {"Frame", "{video-screenshot}"}};
    QVERIFY(f.save());

    MiningViewModel model;
    DeferredScreenshotWriter writer;
    writer.attach(model);
    const QString path = f.data.path() + QStringLiteral("/Show 01.mkv");
    model.setVideoContext(video_context(path, QStringLiteral("Episode 1")));
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.mineEntry(41, content());
    QTRY_COMPARE_WITH_TIMEOUT(writer.paths.size(), 1, 5000);

    model.mineEntry(42, content());
    QTRY_VERIFY_WITH_TIMEOUT(f.anki.actions().count("canAddNotesWithErrorDetail") >= 2, 5000);
    QCOMPARE(writer.paths.size(), 1);
    QCOMPARE(f.anki.actions().count("addNote"), 0);

    QVERIFY(write_file(writer.paths.takeFirst(), QByteArray("frame")));
    model.screenshotFinished(true);
    // The second capture reuses the still the first wrote, so it asks for no
    // new screenshot; both cards still reach addNote and reply in order.
    QCOMPARE(writer.paths.size(), 0);
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 2, 5000);
    QCOMPARE(writer.paths.size(), 0);
    QCOMPARE(replies.at(0).at(0).toInt(), 41);
    QCOMPARE(replies.at(1).at(0).toInt(), 42);
    QCOMPARE(f.anki.actions().count("addNote"), 2);
    QCOMPARE(replies.at(0).at(1).toMap(), mining_payload("added", "Added to Anki.", added_id_text));
    QCOMPARE(replies.at(1).at(1).toMap(), mining_payload("added", "Added to Anki.", added_id_text));
}

void MiningViewModelTest::video_audio_failure_fails_the_add() {
    Fixture f;
    QTemporaryDir media;
    QVERIFY(media.isValid());
    f.anki.responses["getMediaDirPath"] = {{"result", media.path()}};
    const QString args_file = f.data.path() + QStringLiteral("/args.txt");
    qputenv("ARGS_FILE", args_file.toUtf8());
    qputenv("FAKE_EXIT", "1");
    auto& settings = f.config.settings();
    settings.field_mappings = {{"Word", "{expression}"}, {"Clip", "{video-audio-clip}"}};
    QVERIFY(f.save());

    MiningViewModel model;
    model.set_ffmpeg_path(fake_ffmpeg(f.data.path()));
    const QString path = f.data.path() + QStringLiteral("/Show 01.mkv");
    model.setVideoContext(video_context(path, QStringLiteral("Episode 1")));
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.mineEntry(30, content());
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 5000);
    QCOMPARE(replies.first().at(1).toMap(),
             mining_payload("failed", "Unable to capture the subtitle audio clip."));
    QVERIFY(!f.anki.actions().contains("addNote"));

    qputenv("FAKE_EXIT", "0");
    replies.clear();
    f.anki.requests.clear();
    model.mineEntry(31, content());
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 5000);
    QCOMPARE(replies.first().at(1).toMap(),
             mining_payload("added", "Added to Anki.", added_id_text));
}

void MiningViewModelTest::video_capture_falls_back_to_uploads() {
    Fixture f;
    const QString args_file = f.data.path() + QStringLiteral("/args.txt");
    qputenv("ARGS_FILE", args_file.toUtf8());
    auto& settings = f.config.settings();
    settings.field_mappings = {
        {"Word", "{expression}"}, {"Frame", "{video-screenshot}"}, {"Clip", "{video-audio-clip}"}};
    QVERIFY(f.save());

    MiningViewModel model;
    model.set_ffmpeg_path(fake_ffmpeg(f.data.path()));
    ScreenshotWriter writer;
    writer.attach(model);
    const QString path = f.data.path() + QStringLiteral("/Show 01.mkv");
    model.setVideoContext(video_context(path, QStringLiteral("Episode 1")));
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.mineEntry(32, content());
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 5000);
    QCOMPARE(replies.first().at(1).toMap(),
             mining_payload("added", "Added to Anki.", added_id_text));
    QCOMPARE(f.anki.actions().count("getMediaDirPath"), 1);
    QCOMPARE(writer.calls, 1);
    const QString capture_dir = f.data.path() + QStringLiteral("/tmp");
    QVERIFY2(writer.path.startsWith(capture_dir + QStringLiteral("/")), qPrintable(writer.path));
    QCOMPARE(QDir(capture_dir)
                 .entryList(QStringList{QStringLiteral("hoshi-video-*")}, QDir::Files)
                 .size(),
             2);
    const auto note = f.anki.params("addNote").value("note").toObject();
    const auto picture = note.value("picture").toArray();
    QCOMPARE(picture.size(), 1);
    QCOMPARE(picture.at(0).toObject().value("filename").toString(),
             QStringLiteral("hoshi_video_frame_") + sha1_hex(QByteArray("frame")) +
                 QStringLiteral(".jpg"));
    QCOMPARE(picture.at(0).toObject().value("fields").toArray(), QJsonArray{"Frame"});
    const auto audio = note.value("audio").toArray();
    QCOMPARE(audio.size(), 1);
    QCOMPARE(audio.at(0).toObject().value("filename").toString(),
             QStringLiteral("hoshi_video_audio_") + sha1_hex(QByteArray("clip-bytes")) +
                 QStringLiteral(".m4a"));
    QCOMPARE(audio.at(0).toObject().value("fields").toArray(), QJsonArray{"Clip"});
}

void MiningViewModelTest::video_direct_media_is_reused() {
    Fixture f;
    QTemporaryDir media;
    QVERIFY(media.isValid());
    f.anki.responses["getMediaDirPath"] = {{"result", media.path()}};
    const QString args_file = f.data.path() + QStringLiteral("/args.txt");
    qputenv("ARGS_FILE", args_file.toUtf8());
    auto& settings = f.config.settings();
    settings.field_mappings = {
        {"Word", "{expression}"}, {"Frame", "{video-screenshot}"}, {"Clip", "{video-audio-clip}"}};
    QVERIFY(f.save());

    MiningViewModel model;
    model.set_ffmpeg_path(fake_ffmpeg(f.data.path()));
    ScreenshotWriter writer;
    writer.attach(model);
    const QString path = f.data.path() + QStringLiteral("/Show 01.mkv");
    model.setVideoContext(video_context(path, QStringLiteral("Episode 1")));
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.mineEntry(33, content());
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 5000);
    QCOMPARE(replies.first().at(1).toMap(),
             mining_payload("added", "Added to Anki.", added_id_text));
    const auto frame_name = deterministic_name("hoshi_video_frame_", path, 3000, 4000, ".jpg");
    const auto audio_name = deterministic_name("hoshi_video_audio_", path, 2880, 4120, ".m4a");
    auto first_fields =
        f.anki.params("addNote").value("note").toObject().value("fields").toObject();
    QCOMPARE(first_fields.value("Frame").toString(),
             QStringLiteral("<img src=\"%1\">").arg(frame_name));
    QCOMPARE(first_fields.value("Clip").toString(), QStringLiteral("[sound:%1]").arg(audio_name));

    f.anki.requests.clear();
    replies.clear();
    writer.calls = 0;
    QVERIFY(QFile::remove(args_file));
    model.mineEntry(34, content());
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 5000);
    QCOMPARE(replies.first().at(1).toMap(),
             mining_payload("added", "Added to Anki.", added_id_text));
    QCOMPARE(writer.calls, 0);
    QVERIFY(!QFileInfo::exists(args_file));
    QCOMPARE(f.anki.actions().count("getMediaDirPath"), 0);
    QCOMPARE(f.anki.actions().count("addNote"), 1);
    const auto second_fields =
        f.anki.params("addNote").value("note").toObject().value("fields").toObject();
    QCOMPARE(second_fields.value("Frame").toString(),
             QStringLiteral("<img src=\"%1\">").arg(frame_name));
    QCOMPARE(second_fields.value("Clip").toString(), QStringLiteral("[sound:%1]").arg(audio_name));
}

void MiningViewModelTest::video_context_fields_use_the_title() {
    Fixture f;
    auto& settings = f.config.settings();
    settings.field_mappings = {
        {"Word", "{expression}"},         {"Sentence", "{sentence}"},
        {"Title", "{document-title}"},    {"File", "{video-file-name}"},
        {"Sub", "{video-subtitle}"},      {"Start", "{video-cue-start}"},
        {"End", "{video-cue-end}"},       {"Prev", "{video-previous-subtitle}"},
        {"Next", "{video-next-subtitle}"}};
    QVERIFY(f.save());

    MiningViewModel model;
    const QString path = f.data.path() + QStringLiteral("/Show 01.mkv");
    model.setVideoContext(video_context(path, QStringLiteral("Episode 1")));
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.mineEntry(35, content());
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 5000);
    QCOMPARE(replies.first().at(1).toMap(),
             mining_payload("added", "Added to Anki.", added_id_text));
    QCOMPARE(f.anki.actions().count("getMediaDirPath"), 0);
    const auto fields =
        f.anki.params("addNote").value("note").toObject().value("fields").toObject();
    QCOMPARE(fields.value("Sentence").toString(), QString::fromUtf8("現在。"));
    // {document-title} comes from the file name like mpvacious; {video-file-name}
    // keeps the title.
    QCOMPARE(fields.value("Title").toString(), QStringLiteral("Show EP01 (00m03s000ms)"));
    QCOMPARE(fields.value("File").toString(), QStringLiteral("Episode 1"));
    QCOMPARE(fields.value("Sub").toString(), QString::fromUtf8("現在。"));
    QCOMPARE(fields.value("Start").toString(), QStringLiteral("0:00:03.000"));
    QCOMPARE(fields.value("End").toString(), QStringLiteral("0:00:04.000"));
    QCOMPARE(fields.value("Prev").toString(), QString::fromUtf8("前。"));
    QCOMPARE(fields.value("Next").toString(), QString::fromUtf8("次。"));
    QVERIFY(!fields.value("File").toString().contains(QStringLiteral(".mkv")));
}

void MiningViewModelTest::video_context_is_cleared_by_reader_context() {
    Fixture f;
    QTemporaryDir media;
    QVERIFY(media.isValid());
    f.anki.responses["getMediaDirPath"] = {{"result", media.path()}};
    auto& settings = f.config.settings();
    settings.field_mappings = {
        {"Word", "{expression}"}, {"Frame", "{video-screenshot}"}, {"Sentence", "{sentence}"}};
    QVERIFY(f.save());

    MiningViewModel model;
    ScreenshotWriter writer;
    writer.attach(model);
    const QString path = f.data.path() + QStringLiteral("/Show 01.mkv");
    QSignalSpy replies(&model, &MiningViewModel::replyReady);

    model.setVideoContext(video_context(path, QStringLiteral("Episode 1")));
    model.mineEntry(36, content());
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 5000);
    QCOMPARE(writer.calls, 1);
    QCOMPARE(f.anki.actions().count("getMediaDirPath"), 1);

    // The reader/dictionary context clears the video context.
    f.anki.requests.clear();
    replies.clear();
    writer.calls = 0;
    model.setContext(QStringLiteral("reader sentence"), QStringLiteral("Book"), {}, {});
    model.mineEntry(37, content());
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 5000);
    QCOMPARE(replies.first().at(1).toMap(),
             mining_payload("added", "Added to Anki.", added_id_text));
    QCOMPARE(writer.calls, 0);
    QCOMPARE(f.anki.actions().count("getMediaDirPath"), 0);
    auto note = f.anki.params("addNote").value("note").toObject();
    auto fields = note.value("fields").toObject();
    QCOMPARE(fields.value("Sentence").toString(), QStringLiteral("reader sentence"));
    QVERIFY(!note.contains("picture"));

    f.anki.requests.clear();
    replies.clear();
    model.setVideoContext(video_context(path, QStringLiteral("Episode 1")));
    model.clearVideoContext();
    model.mineEntry(38, content());
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 5000);
    QCOMPARE(replies.first().at(1).toMap(),
             mining_payload("added", "Added to Anki.", added_id_text));
    QCOMPARE(writer.calls, 0);
    QCOMPARE(f.anki.actions().count("getMediaDirPath"), 0);
}

// PopupView.mineEntry and AnkiManager.needsSasayakiAudio: the clip is asked
// for only after the preflight, with a cue, an exact mapping and a reader
// context, and the add waits for the answer.
void MiningViewModelTest::sasayaki_audio_is_requested_after_preflight() {
    Fixture f;
    auto& settings = f.config.settings();
    settings.field_mappings = {{"Word", "{expression}"}, {"Sound", "{sasayaki-audio}"}};
    settings.audio_compression_format = AudioCompressionFormat::aac;
    settings.audio_compression_bitrate_kbps = 64;
    QVERIFY(f.save());

    MiningViewModel model;
    model.setContext(QString::fromUtf8("世界です。"), QStringLiteral("Book"), {}, {});
    model.setSasayakiCue(QStringLiteral("cue-1"));
    QSignalSpy requests(&model, &MiningViewModel::sasayakiAudioRequested);
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.mineEntry(1, content());

    QTRY_COMPARE_WITH_TIMEOUT(requests.size(), 1, 1500);
    QCOMPARE(requests.first().at(0).toString(), QStringLiteral("cue-1"));
    QCOMPARE(requests.first().at(1).toString(), QString::fromUtf8("世界です。"));
    QCOMPARE(requests.first().at(2).toInt(), 0);
    QCOMPARE(requests.first().at(3).toInt(), 64);
    QVERIFY(!f.anki.actions().contains("addNote"));

    model.sasayakiAudioReady(QByteArray("abc"));
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 1500);
    QCOMPARE(replies.first().at(1).toMap(),
             mining_payload("added", "Added to Anki.", added_id_text));
    const auto note = f.anki.params("addNote").value("note").toObject();
    QCOMPARE(note.value("audio").toArray(),
             (QJsonArray{QJsonObject{{"data", "YWJj"},
                                     {"filename",
                                      QStringLiteral("hoshi_sasayaki_") +
                                          sha1_hex(QByteArray("abc")) + QStringLiteral(".m4a")},
                                     {"fields", QJsonArray{"Sound"}}}}));
}

// PopupView.mineEntry reads its popup's sasayakiCue: a later lookup that
// sets another cue during the duplicate preflight does not change this mine's
// clip.
void MiningViewModelTest::sasayaki_cue_is_the_one_set_when_the_mine_started() {
    Fixture f;
    f.config.settings().field_mappings = {{"Word", "{expression}"}, {"Sound", "{sasayaki-audio}"}};
    QVERIFY(f.save());

    MiningViewModel model;
    model.setContext(QString::fromUtf8("世界です。"), QStringLiteral("Book"), {}, {});
    model.setSasayakiCue(QStringLiteral("cue-1"));
    QSignalSpy requests(&model, &MiningViewModel::sasayakiAudioRequested);
    f.anki.deferred_action = "canAddNotesWithErrorDetail";
    model.mineEntry(1, content());
    QTRY_VERIFY_WITH_TIMEOUT(f.anki.deferred_socket != nullptr, 1500);
    f.anki.deferred_action.clear();

    model.setSasayakiCue(QStringLiteral("cue-2"));
    f.anki.release_response();
    QTRY_COMPARE_WITH_TIMEOUT(requests.size(), 1, 1500);
    QCOMPARE(requests.first().at(0).toString(), QStringLiteral("cue-1"));
}

void MiningViewModelTest::sasayaki_audio_requests_the_settings_format() {
    Fixture f;
    auto& settings = f.config.settings();
    settings.field_mappings = {{"Word", "{expression}"}, {"Sound", "{sasayaki-audio}"}};
    settings.audio_compression_format = AudioCompressionFormat::mp3;
    settings.audio_compression_bitrate_kbps = 192;
    QVERIFY(f.save());

    MiningViewModel model;
    model.setContext(QString::fromUtf8("世界です。"), QStringLiteral("Book"), {}, {});
    model.setSasayakiCue(QStringLiteral("cue-1"));
    QSignalSpy requests(&model, &MiningViewModel::sasayakiAudioRequested);
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.mineEntry(5, content());

    QTRY_COMPARE_WITH_TIMEOUT(requests.size(), 1, 1500);
    QCOMPARE(requests.first().at(2).toInt(), 1);
    QCOMPARE(requests.first().at(3).toInt(), 192);

    model.sasayakiAudioReady(QByteArray("abc"));
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 1500);
    const auto note = f.anki.params("addNote").value("note").toObject();
    QCOMPARE(note.value("audio").toArray().at(0).toObject().value("filename").toString(),
             QStringLiteral("hoshi_sasayaki_") + sha1_hex(QByteArray("abc")) +
                 QStringLiteral(".mp3"));
}

void MiningViewModelTest::sasayaki_audio_requires_a_cue() {
    Fixture f;
    f.config.settings().field_mappings = {{"Word", "{expression}"}, {"Sound", "{sasayaki-audio}"}};
    QVERIFY(f.save());

    MiningViewModel model;
    model.setContext(QString::fromUtf8("世界です。"), QStringLiteral("Book"), {}, {});
    model.setSasayakiCue(QString());
    QSignalSpy requests(&model, &MiningViewModel::sasayakiAudioRequested);
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.mineEntry(2, content());

    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 1500);
    QCOMPARE(requests.size(), 0);
    QCOMPARE(f.anki.actions().count("addNote"), 1);
    const auto note = f.anki.params("addNote").value("note").toObject();
    QVERIFY(!note.contains("audio"));
    QVERIFY(!note.value("fields").toObject().contains("Sound"));
}

void MiningViewModelTest::sasayaki_audio_requires_the_mapping() {
    Fixture f;
    f.config.settings().field_mappings = {{"Word", "{expression}"}};
    QVERIFY(f.save());

    MiningViewModel model;
    model.setContext(QString::fromUtf8("世界です。"), QStringLiteral("Book"), {}, {});
    model.setSasayakiCue(QStringLiteral("cue-1"));
    QSignalSpy requests(&model, &MiningViewModel::sasayakiAudioRequested);
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.mineEntry(3, content());

    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 1500);
    QCOMPARE(requests.size(), 0);
    QCOMPARE(f.anki.actions().count("addNote"), 1);
    QVERIFY(!f.anki.params("addNote").value("note").toObject().contains("audio"));
}

void MiningViewModelTest::sasayaki_empty_answer_adds_without_audio() {
    Fixture f;
    f.config.settings().field_mappings = {{"Word", "{expression}"}, {"Sound", "{sasayaki-audio}"}};
    QVERIFY(f.save());

    MiningViewModel model;
    model.setContext(QString::fromUtf8("世界です。"), QStringLiteral("Book"), {}, {});
    model.setSasayakiCue(QStringLiteral("cue-1"));
    QSignalSpy requests(&model, &MiningViewModel::sasayakiAudioRequested);
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.mineEntry(4, content());
    QTRY_COMPARE_WITH_TIMEOUT(requests.size(), 1, 1500);
    QVERIFY(!f.anki.actions().contains("addNote"));

    model.sasayakiAudioReady(QByteArray());
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 1500);
    QCOMPARE(replies.first().at(1).toMap(),
             mining_payload("added", "Added to Anki.", added_id_text));
    const auto note = f.anki.params("addNote").value("note").toObject();
    QVERIFY(!note.contains("audio"));
    QVERIFY(!note.value("fields").toObject().contains("Sound"));
}

void MiningViewModelTest::sasayaki_requests_answer_in_order() {
    Fixture f;
    f.config.settings().field_mappings = {{"Word", "{expression}"}, {"Sound", "{sasayaki-audio}"}};
    QVERIFY(f.save());

    MiningViewModel model;
    model.setSasayakiCue(QStringLiteral("cue-1"));
    QSignalSpy requests(&model, &MiningViewModel::sasayakiAudioRequested);
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.setContext(QString::fromUtf8("一文。"), QStringLiteral("Book"), {}, {});
    model.mineEntry(1, QVariantMap{{"expression", QStringLiteral("one")}});
    QTRY_COMPARE_WITH_TIMEOUT(requests.size(), 1, 1500);
    model.setContext(QString::fromUtf8("二文。"), QStringLiteral("Book"), {}, {});
    model.mineEntry(2, QVariantMap{{"expression", QStringLiteral("two")}});
    QTRY_COMPARE_WITH_TIMEOUT(requests.size(), 2, 1500);
    QCOMPARE(requests.at(0).at(1).toString(), QString::fromUtf8("一文。"));
    QCOMPARE(requests.at(1).at(1).toString(), QString::fromUtf8("二文。"));
    QCOMPARE(f.anki.actions().count("addNote"), 0);

    model.sasayakiAudioReady(QByteArray("abc"));
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 1500);
    QCOMPARE(replies.at(0).at(0).toInt(), 1);
    QCOMPARE(f.anki.actions().count("addNote"), 1);

    model.sasayakiAudioReady(QByteArray("def"));
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 2, 1500);
    QCOMPARE(replies.at(1).at(0).toInt(), 2);
    QCOMPARE(f.anki.actions().count("addNote"), 2);

    QList<QJsonObject> notes;
    for (const auto& request : f.anki.requests) {
        if (request.value("action").toString() == "addNote") {
            notes.append(request.value("params").toObject().value("note").toObject());
        }
    }
    QCOMPARE(notes.size(), 2);
    QCOMPARE(notes.at(0).value("fields").toObject().value("Word").toString(),
             QStringLiteral("one"));
    QCOMPARE(notes.at(1).value("fields").toObject().value("Word").toString(),
             QStringLiteral("two"));
    QCOMPARE(notes.at(0).value("audio").toArray().at(0).toObject().value("data").toString(),
             QStringLiteral("YWJj"));
    QCOMPARE(notes.at(1).value("audio").toArray().at(0).toObject().value("data").toString(),
             QStringLiteral("ZGVm"));
}

void MiningViewModelTest::sasayaki_profile_change_during_request_fails() {
    Fixture f;
    f.config.settings().field_mappings = {{"Word", "{expression}"}, {"Sound", "{sasayaki-audio}"}};
    QVERIFY(f.save());
    const auto other = f.profiles.create_profile(
        "Other", niratan::profiles::ContentLanguage::japanese, f.profiles.active_profile().id);
    QVERIFY(other.profile.has_value());

    MiningViewModel model;
    model.setContext(QString::fromUtf8("世界です。"), QStringLiteral("Book"), {}, {});
    model.setSasayakiCue(QStringLiteral("cue-1"));
    QSignalSpy requests(&model, &MiningViewModel::sasayakiAudioRequested);
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.mineEntry(7, content());
    QTRY_COMPARE_WITH_TIMEOUT(requests.size(), 1, 1500);

    QVERIFY(!f.profiles.set_active_profile(other.profile->id).has_value());
    model.sasayakiAudioReady(QByteArray("abc"));
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 1500);
    QCOMPARE(replies.first().at(1).toMap(),
             mining_payload("failed", "The active Profile changed. Try adding the card again."));
    QVERIFY(!f.anki.actions().contains("addNote"));
}

namespace {

const QString waiting = QStringLiteral("Waiting to send to Anki.");

niratan::anki::AnkiConnectResult unreachable_reply() {
    return {false, {}, "Connection refused", true};
}

niratan::anki::QueuedNote queued_note(const std::string& word) {
    return {{word, "Model", "Reading", 1.0}, {{"Word", word}}, {"queued"}, {}};
}

// The addNote note of the first multi request the stub received.
QJsonObject multi_note(const AnkiStub& anki) {
    const auto actions = anki.params(QStringLiteral("multi")).value("actions").toArray();
    return actions.isEmpty()
        ? QJsonObject{}
        : actions.last().toObject().value("params").toObject().value("note").toObject();
}

}  // namespace

// Hoshi Reader 3faf24c AnkiQueue.shared. A note queued from one host is
// seen by another, survives both, and the owner sends it with none open.
void MiningViewModelTest::one_queue_serves_every_host_and_outlives_them() {
    Fixture f;
    QVERIFY(f.save());
    f.anki.responses["version"] = {{"result", 6}};
    f.anki.responses["multi"] = {{"result", QJsonArray{QJsonObject{{"result", 5}}}}};
    const auto owner = niratan::viewmodels::AnkiQueueBackend::shared();
    QVERIFY(owner);
    const quint16 port = f.anki.server.serverPort();
    f.anki.server.close();
    {
        MiningViewModel reader_host;
        QSignalSpy replies(&reader_host, &MiningViewModel::replyReady);
        reader_host.mineEntry(1, content());
        QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 5000);
        QCOMPARE(replies.first().at(1).toMap(), mining_payload(QStringLiteral("added"), waiting));
    }
    QCOMPARE(owner->queue().notes().size(), std::size_t(1));
    {
        MiningViewModel video_host;
        QSignalSpy replies(&video_host, &MiningViewModel::replyReady);
        video_host.duplicateCheck(2, expression);
        QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 5000);
        QVERIFY(replies.first().at(1).toMap().value("isDuplicate").toBool());
    }
    QCOMPARE(niratan::viewmodels::AnkiQueueBackend::shared(), owner);
    QCOMPARE(owner->queue().notes().size(), std::size_t(1));

    QVERIFY(f.anki.server.listen(QHostAddress::LocalHost, port));
    owner->ping_if_queued();
    QTRY_COMPARE_WITH_TIMEOUT(f.anki.actions(), (QStringList{"version", "multi"}), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(owner->queue().notes().empty(), 5000);
    QCOMPARE(multi_note(f.anki).value("fields").toObject(), (QJsonObject{{"Word", expression}}));
}

// addNoteAnkiConnect pings after queueing, so a note mined just before
// Anki starts goes out as soon as it answers.
void MiningViewModelTest::a_queued_note_pings_and_goes_out_when_anki_answers() {
    Fixture f;
    QVERIFY(f.save());
    f.anki.responses["version"] = {{"result", 6}};
    f.anki.responses["multi"] = {{"result", QJsonArray{QJsonObject{{"result", 5}}}}};
    const auto owner = niratan::viewmodels::AnkiQueueBackend::shared();
    QVERIFY(owner);
    owner->reachability().record(unreachable_reply());
    MiningViewModel model;
    QSignalSpy replies(&model, &MiningViewModel::replyReady);
    model.mineEntry(1, content());
    QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 5000);
    QCOMPARE(replies.first().at(1).toMap(), mining_payload(QStringLiteral("added"), waiting));
    QTRY_COMPARE_WITH_TIMEOUT(f.anki.actions(), (QStringList{"version", "multi"}), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(owner->queue().notes().empty(), 5000);
    QVERIFY(owner->reachability().reachable());
    const auto note = multi_note(f.anki);
    QCOMPARE(note.value("deckName").toString(), QStringLiteral("Reading"));
    QCOMPARE(note.value("modelName").toString(), QStringLiteral("Model"));
    QCOMPARE(note.value("fields").toObject(), (QJsonObject{{"Word", expression}}));
}

// pingAnkiConnect. Any reply, an AnkiConnect error included, marks
// AnkiConnect reachable and sends; a refused connection marks it unreachable
// and sends nothing else.
void MiningViewModelTest::a_ping_reply_of_any_kind_sends_and_an_unreachable_one_does_not() {
    Fixture f;
    QVERIFY(f.save());
    f.anki.responses["version"] = {{"error", "collection is not available"}};
    f.anki.responses["multi"] = {{"result", QJsonArray{QJsonObject{{"result", 5}}}}};
    const auto owner = niratan::viewmodels::AnkiQueueBackend::shared();
    QVERIFY(owner);
    owner->queue().add(queued_note("first"));
    const quint16 port = f.anki.server.serverPort();
    f.anki.server.close();

    owner->ping();
    QTRY_VERIFY_WITH_TIMEOUT(!owner->reachability().reachable(), 5000);
    QCOMPARE(owner->queue().notes().size(), std::size_t(1));
    QVERIFY(!owner->queue().notes().front().last_error);

    QVERIFY(f.anki.server.listen(QHostAddress::LocalHost, port));
    owner->ping();
    QTRY_COMPARE_WITH_TIMEOUT(f.anki.actions(), (QStringList{"version", "multi"}), 5000);
    QVERIFY(owner->reachability().reachable());
    QCOMPARE(f.anki.params(QStringLiteral("version")), QJsonObject{});
    QTRY_VERIFY_WITH_TIMEOUT(owner->queue().notes().empty(), 5000);
}

// AnkiManager.init pings; Linux only with a queued note.
void MiningViewModelTest::start_without_queued_notes_sends_nothing() {
    Fixture f;
    QVERIFY(f.save());
    f.anki.responses["version"] = {{"result", 6}};
    const auto owner = niratan::viewmodels::AnkiQueueBackend::shared();
    QVERIFY(owner);
    owner->start();
    owner->ping_if_queued();
    QTest::qWait(300);
    QVERIFY(f.anki.actions().isEmpty());
}

void MiningViewModelTest::start_with_a_queued_note_pings() {
    Fixture f;
    QVERIFY(f.save());
    f.anki.responses["version"] = {{"result", 6}};
    f.anki.responses["multi"] = {{"result", QJsonArray{QJsonObject{{"result", 5}}}}};
    const auto owner = niratan::viewmodels::AnkiQueueBackend::shared();
    QVERIFY(owner);
    owner->queue().add(queued_note("first"));
    owner->start();
    QTRY_COMPARE_WITH_TIMEOUT(f.anki.actions(), (QStringList{"version", "multi"}), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(owner->queue().notes().empty(), 5000);
}

QTEST_GUILESS_MAIN(MiningViewModelTest)
#include "tst_mining_view_model.moc"
