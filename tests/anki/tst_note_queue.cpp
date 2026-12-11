// SPDX-License-Identifier: GPL-3.0-or-later
//
// Follows Hoshi Reader 3faf24c: Core/Anki/AnkiQueue.swift (init, add, remove,
// setError, save), Models/Anki.swift (AnkiQueuedNote, AnkiPendingNote),
// Core/Anki/AnkiManager.swift (sendQueuedNotes, removeQueued, send(_:),
// mediaFiles(of:), discardMedia(of:), ankiConnectAction, duplicateOptions,
// isAnkiConnectReachable), Core/Anki/AnkiSyncManager+Notes.swift (matches,
// wordKey, deckMatches), AnkiSyncManager+MediaQueue.swift (queueMedia) and
// Core/BookStorage.swift (save, load). Hoshi has no test script for the
// queue, so the cases follow those branches directly.

#include "services/anki/note_queue.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

#include <deque>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "services/anki/anki_config.h"

using namespace niratan::anki;

namespace {

bool write_file(const std::filesystem::path& path, const QByteArray& bytes) {
    std::filesystem::create_directories(path.parent_path());
    QFile file(QString::fromStdString(path.string()));
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
        file.write(bytes) == bytes.size();
}

// A queue media file written as an earlier store_media would have left it.
bool put_media(const std::filesystem::path& root, const char* name, const QByteArray& bytes) {
    return write_file(root / "anki_media_queue" / name, bytes);
}

QByteArray read_file(const std::filesystem::path& path) {
    QFile file(QString::fromStdString(path.string()));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

QueuedNote note(std::string word, double added = 800000000.25,
                std::map<std::string, std::string, std::less<>> fields = {},
                std::vector<std::string> tags = {}) {
    return {{std::move(word), "Model", "Deck", added}, std::move(fields), std::move(tags), {}};
}

AnkiConnectResult unreachable_reply() {
    return {false, {}, "Connection refused", true};
}

AnkiConnectResult multi_success() {
    return {true, QJsonArray{QJsonObject{{"result", 1}, {"error", QJsonValue::Null}}}, {}};
}

QJsonObject action(const QString& name, const QJsonObject& params, const QString& key = {}) {
    QJsonObject object{{"action", name}, {"version", 6}, {"params", params}};
    if (!key.isEmpty()) {
        object.insert("key", key);
    }
    return object;
}

struct SenderFixture {
    QTemporaryDir data;
    std::filesystem::path root = data.path().toStdString();
    NoteQueue queue{root};
    AnkiReachability reachability;
    DuplicateLookupService words{root};
    AnkiSettings settings;
    QStringList actions;
    std::vector<std::optional<QJsonObject>> params;
    std::deque<AnkiConnectResult> replies;
    bool defer = false;
    AnkiConnectClient::Callback pending;
    std::function<void()> on_request;
    std::vector<bool> sending_changes;

    NoteQueueSender sender{queue, reachability, words,
                           [this](std::string name, std::optional<QJsonObject> body,
                                  AnkiConnectClient::Callback callback) {
                               actions << QString::fromStdString(name);
                               params.push_back(std::move(body));
                               if (on_request) {
                                   on_request();
                               }
                               if (defer) {
                                   pending = std::move(callback);
                                   return;
                               }
                               AnkiConnectResult reply = multi_success();
                               if (!replies.empty()) {
                                   reply = replies.front();
                                   replies.pop_front();
                               }
                               callback(reply);
                           },
                           [this]() -> const AnkiSettings& { return settings; }};

    SenderFixture() {
        settings.selected_deck = "Deck";
        settings.selected_note_type = "Model";
        sender.set_sending_observer([this](bool sending) { sending_changes.push_back(sending); });
    }

    std::vector<std::string> queued_words() const {
        std::vector<std::string> result;
        for (const auto& entry : queue.notes()) {
            result.push_back(entry.pending.word);
        }
        return result;
    }

    // The word of the addNote action of each multi request, in order.
    QStringList sent_words() const {
        QStringList result;
        for (const auto& body : params) {
            if (!body) {
                continue;
            }
            const auto list = body->value("actions").toArray();
            if (list.isEmpty()) {
                continue;
            }
            result << list.last()
                          .toObject()
                          .value("params")
                          .toObject()
                          .value("note")
                          .toObject()
                          .value("fields")
                          .toObject()
                          .value("Front")
                          .toString();
        }
        return result;
    }
};

QueuedNote front_note(std::string word, std::map<std::string, std::string, std::less<>> extra = {},
                      double added = 1.0) {
    extra.emplace("Front", word);
    return note(std::move(word), added, std::move(extra));
}

}  // namespace

class NoteQueueTest : public QObject {
    Q_OBJECT

   private slots:
    void the_file_is_an_indented_array_of_entries();
    void added_is_now_in_reference_date_seconds();
    void a_missing_or_undecodable_file_is_an_empty_queue_data();
    void a_missing_or_undecodable_file_is_an_empty_queue();
    void a_stored_file_loads_in_order();
    void a_damaged_file_is_replaced_on_the_next_change();
    void remove_drops_every_entry_with_that_pending_note();
    void set_error_marks_the_first_match_only();
    void store_media_keeps_the_first_bytes();
    void media_files_are_the_files_a_field_names();
    void remove_queued_keeps_media_another_entry_names();
    void every_change_notifies_once_after_it_is_stored();
    void matching_follows_word_model_and_scope_data();
    void matching_follows_word_model_and_scope();
    void reachability_follows_every_reply();
    void sending_does_nothing_while_unreachable();
    void a_pass_runs_once_at_a_time_and_reports_it();
    void a_pass_sends_entries_added_during_it_and_tries_each_once();
    void an_entry_is_one_multi_request_data();
    void an_entry_is_one_multi_request();
    void reply_errors_follow_the_multi_results_data();
    void reply_errors_follow_the_multi_results();
    void a_sent_entry_is_removed_with_its_media_and_its_word_saved();
    void a_duplicate_error_discards_the_entry();
    void an_unreachable_failure_stops_the_pass();
    void a_pass_that_sent_syncs_when_forced_data();
    void a_pass_that_sent_syncs_when_forced();
};

// B1: AnkiQueuedNote/AnkiPendingNote Codable with JSONEncoder defaults and
// BookStorage.save (.prettyPrinted, .atomic).
void NoteQueueTest::the_file_is_an_indented_array_of_entries() {
    QTemporaryDir data;
    QVERIFY(data.isValid());
    const std::filesystem::path root = data.path().toStdString();
    QCOMPARE(note_queue_path(root), root / "anki_note_queue.json");
    NoteQueue queue(root);
    queue.add(note("決定", 800000000.25, {{"Front", "決定"}, {"Back", ""}}, {"a", "b"}));
    queue.add(note("other", 2.5));
    queue.set_error("model was not found", note("other", 2.5).pending);

    const QByteArray bytes = read_file(note_queue_path(root));
    QVERIFY(bytes.contains('\n'));
    const QJsonDocument document = QJsonDocument::fromJson(bytes);
    QVERIFY(document.isArray());
    const QJsonArray expected{
        QJsonObject{{"pending",
                     QJsonObject{{"word", "決定"},
                                 {"noteType", "Model"},
                                 {"deck", "Deck"},
                                 {"added", 800000000.25}}},
                    {"fields", QJsonObject{{"Front", "決定"}, {"Back", ""}}},
                    {"tags", QJsonArray{"a", "b"}}},
        QJsonObject{
            {"pending",
             QJsonObject{
                 {"word", "other"}, {"noteType", "Model"}, {"deck", "Deck"}, {"added", 2.5}}},
            {"fields", QJsonObject{}},
            {"tags", QJsonArray{}},
            {"lastError", "model was not found"}}};
    QCOMPARE(document.array(), expected);
}

// B1: Date() encodes as seconds since the reference date, with fractions.
void NoteQueueTest::added_is_now_in_reference_date_seconds() {
    constexpr double reference_offset = 978307200.0;
    const double before = QDateTime::currentMSecsSinceEpoch() / 1000.0 - reference_offset;
    const double now = reference_date_now();
    const double after = QDateTime::currentMSecsSinceEpoch() / 1000.0 - reference_offset;
    QVERIFY2(now >= before - 0.001 && now <= after + 0.001, QByteArray::number(now, 'f', 3));
}

// B2: AnkiQueue.init, BookStorage.load `?? []`.
void NoteQueueTest::a_missing_or_undecodable_file_is_an_empty_queue_data() {
    QTest::addColumn<QByteArray>("bytes");
    QTest::newRow("missing") << QByteArray();
    QTest::newRow("not json") << QByteArray("not json");
    QTest::newRow("object") << QByteArray(R"({"pending":{}})");
    QTest::newRow("missing tags") << QByteArray(
        R"([{"pending":{"word":"a","noteType":"M","deck":"D","added":1},"fields":{}}])");
    QTest::newRow("date as string") << QByteArray(
        R"([{"pending":{"word":"a","noteType":"M","deck":"D","added":"x"},"fields":{},"tags":[]}])");
    QTest::newRow("one bad entry")
        << QByteArray(R"([{"pending":{"word":"a","noteType":"M","deck":"D","added":1},)"
                      R"("fields":{},"tags":[]},)"
                      R"({"pending":{"word":"b","noteType":"M","deck":"D","added":1},)"
                      R"("fields":{"F":3},"tags":[]}])");
}

void NoteQueueTest::a_missing_or_undecodable_file_is_an_empty_queue() {
    QFETCH(QByteArray, bytes);
    QTemporaryDir data;
    QVERIFY(data.isValid());
    const std::filesystem::path root = data.path().toStdString();
    if (!bytes.isEmpty()) {
        QVERIFY(write_file(note_queue_path(root), bytes));
    }
    NoteQueue queue(root);
    QVERIFY(queue.notes().empty());
    if (!bytes.isEmpty()) {
        QCOMPARE(read_file(note_queue_path(root)), bytes);
    }
}

// B2: entries keep file order; a null lastError reads as absent.
void NoteQueueTest::a_stored_file_loads_in_order() {
    QTemporaryDir data;
    QVERIFY(data.isValid());
    const std::filesystem::path root = data.path().toStdString();
    QVERIFY(write_file(note_queue_path(root),
                       R"([{"pending":{"word":"b","noteType":"M","deck":"D","added":3.75},)"
                       R"("fields":{"F":"x"},"tags":["t"],"lastError":"boom"},)"
                       R"({"pending":{"word":"a","noteType":"M2","deck":"D2","added":1},)"
                       R"("fields":{},"tags":[],"lastError":null}])"));
    NoteQueue queue(root);
    const std::vector<QueuedNote> expected{
        {{"b", "M", "D", 3.75}, {{"F", "x"}}, {"t"}, std::string("boom")},
        {{"a", "M2", "D2", 1.0}, {}, {}, std::nullopt}};
    QCOMPARE(queue.notes(), expected);
}

// B1/B2: Swift's atomic write replaces whatever the file held.
void NoteQueueTest::a_damaged_file_is_replaced_on_the_next_change() {
    QTemporaryDir data;
    QVERIFY(data.isValid());
    const std::filesystem::path root = data.path().toStdString();
    QVERIFY(write_file(note_queue_path(root), "{ broken"));
    NoteQueue queue(root);
    queue.add(note("a", 1.0));
    const QJsonDocument document = QJsonDocument::fromJson(read_file(note_queue_path(root)));
    QVERIFY(document.isArray());
    QCOMPARE(document.array().size(), 1);
    NoteQueue reloaded(root);
    QCOMPARE(reloaded.notes(), std::vector<QueuedNote>{note("a", 1.0)});
}

// B3: AnkiQueue.remove compares the whole AnkiPendingNote.
void NoteQueueTest::remove_drops_every_entry_with_that_pending_note() {
    QTemporaryDir data;
    QVERIFY(data.isValid());
    const std::filesystem::path root = data.path().toStdString();
    NoteQueue queue(root);
    queue.add(note("a", 1.0, {{"F", "first"}}));
    queue.add(note("a", 2.0));
    queue.add(note("a", 1.0, {{"F", "second"}}));
    QueuedNote other_deck = note("a", 1.0);
    other_deck.pending.deck = "Other";
    queue.add(other_deck);
    QCOMPARE(queue.notes().size(), std::size_t(4));

    queue.remove(note("a", 1.0).pending);
    const std::vector<QueuedNote> expected{note("a", 2.0), other_deck};
    QCOMPARE(queue.notes(), expected);
    QCOMPARE(NoteQueue(root).notes(), expected);
}

// B3: AnkiQueue.setError.
void NoteQueueTest::set_error_marks_the_first_match_only() {
    QTemporaryDir data;
    QVERIFY(data.isValid());
    const std::filesystem::path root = data.path().toStdString();
    NoteQueue queue(root);
    queue.add(note("a", 1.0, {{"F", "first"}}));
    queue.add(note("a", 1.0, {{"F", "second"}}));
    queue.set_error("boom", note("a", 1.0).pending);
    QCOMPARE(queue.notes().size(), std::size_t(2));
    QCOMPARE(queue.notes()[0].last_error, std::optional<std::string>("boom"));
    QCOMPARE(queue.notes()[1].last_error, std::optional<std::string>());
    QCOMPARE(NoteQueue(root).notes()[0].last_error, std::optional<std::string>("boom"));

    const QByteArray before = read_file(note_queue_path(root));
    queue.set_error("ignored", note("missing", 1.0).pending);
    QCOMPARE(queue.notes()[1].last_error, std::optional<std::string>());
    QCOMPARE(read_file(note_queue_path(root)), before);
}

// B4: AnkiSyncManager.mediaDirectory and queueMedia (write only when absent).
void NoteQueueTest::store_media_keeps_the_first_bytes() {
    QTemporaryDir data;
    QVERIFY(data.isValid());
    const std::filesystem::path root = data.path().toStdString();
    QCOMPARE(queue_media_directory(root), root / "anki_media_queue");
    NoteQueue queue(root);
    QCOMPARE(queue.media_directory(), root / "anki_media_queue");
    QVERIFY(queue.store_media("hoshi_audio_1.mp3", "first"));
    QVERIFY(queue.store_media("hoshi_audio_1.mp3", "second"));
    QCOMPARE(read_file(root / "anki_media_queue" / "hoshi_audio_1.mp3"), QByteArray("first"));
}

// B4: mediaFiles(of:) keeps the files a field value contains by name.
void NoteQueueTest::media_files_are_the_files_a_field_names() {
    QTemporaryDir data;
    QVERIFY(data.isValid());
    const std::filesystem::path root = data.path().toStdString();
    NoteQueue queue(root);
    QVERIFY(put_media(root, "hoshi_cover_2.png", "c"));
    QVERIFY(put_media(root, "hoshi_audio_1.mp3", "a"));
    QVERIFY(put_media(root, "unrelated.png", "u"));
    const QueuedNote entry = note(
        "a", 1.0,
        {{"Audio", "[sound:hoshi_audio_1.mp3]"}, {"Picture", "x <img src=\"hoshi_cover_2.png\">"}});
    const std::vector<std::filesystem::path> expected{
        root / "anki_media_queue" / "hoshi_audio_1.mp3",
        root / "anki_media_queue" / "hoshi_cover_2.png"};
    QCOMPARE(queue.media_files(entry), expected);
    QVERIFY(queue.media_files(note("b", 1.0, {{"F", "none"}})).empty());
}

// B5: removeQueued and discardMedia(of:).
void NoteQueueTest::remove_queued_keeps_media_another_entry_names() {
    QTemporaryDir data;
    QVERIFY(data.isValid());
    const std::filesystem::path root = data.path().toStdString();
    NoteQueue queue(root);
    QVERIFY(put_media(root, "shared.mp3", "s"));
    QVERIFY(put_media(root, "own.png", "o"));
    const QueuedNote first = note("a", 1.0, {{"A", "[sound:shared.mp3]"}, {"P", "own.png"}});
    const QueuedNote second = note("b", 2.0, {{"A", "[sound:shared.mp3]"}});
    queue.add(first);
    queue.add(second);

    queue.remove_queued(first);
    QCOMPARE(queue.notes(), std::vector<QueuedNote>{second});
    QVERIFY(std::filesystem::exists(root / "anki_media_queue" / "shared.mp3"));
    QVERIFY(!std::filesystem::exists(root / "anki_media_queue" / "own.png"));

    queue.remove_queued(second);
    QVERIFY(queue.notes().empty());
    QVERIFY(!std::filesystem::exists(root / "anki_media_queue" / "shared.mp3"));
}

// anki/queue-settings: AnkiQueue is @Observable, so AnkiView and AnkiQueueView
// follow notes from any writer. Each change is heard once, with the stored
// file and the media already matching notes().
void NoteQueueTest::every_change_notifies_once_after_it_is_stored() {
    QTemporaryDir data;
    QVERIFY(data.isValid());
    const std::filesystem::path root = data.path().toStdString();
    NoteQueue queue(root);
    QVERIFY(put_media(root, "own.png", "o"));
    std::vector<std::size_t> heard;
    std::vector<qsizetype> stored;
    std::vector<bool> media_left;
    queue.set_change_observer([&] {
        heard.push_back(queue.notes().size());
        stored.push_back(
            QJsonDocument::fromJson(read_file(root / "anki_note_queue.json")).array().size());
        media_left.push_back(std::filesystem::exists(root / "anki_media_queue" / "own.png"));
    });
    const QueuedNote first = note("a", 1.0, {{"P", "<img src=\"own.png\">"}});
    const QueuedNote second = note("b", 2.0);

    queue.add(first);
    QCOMPARE(heard, (std::vector<std::size_t>{1}));
    QCOMPARE(stored, (std::vector<qsizetype>{1}));
    queue.add(second);
    QCOMPARE(heard, (std::vector<std::size_t>{1, 2}));

    queue.set_error("model was not found", second.pending);
    QCOMPARE(heard, (std::vector<std::size_t>{1, 2, 2}));
    queue.set_error("no such entry", note("c", 3.0).pending);
    QCOMPARE(heard.size(), std::size_t(3));

    queue.remove_queued(first);
    QCOMPARE(heard, (std::vector<std::size_t>{1, 2, 2, 1}));
    QCOMPARE(stored, (std::vector<qsizetype>{1, 2, 2, 1}));
    QCOMPARE(media_left.back(), false);

    queue.remove(second.pending);
    QCOMPARE(heard, (std::vector<std::size_t>{1, 2, 2, 1, 0}));
    QCOMPARE(stored.back(), qsizetype(0));
}

// B6: AnkiSyncManager.matches, wordKey (NFC) and deckMatches.
void NoteQueueTest::matching_follows_word_model_and_scope_data() {
    QTest::addColumn<QString>("entry_word");
    QTest::addColumn<QString>("entry_type");
    QTest::addColumn<QString>("entry_deck");
    QTest::addColumn<QString>("word");
    QTest::addColumn<QString>("type");
    QTest::addColumn<QString>("deck");
    QTest::addColumn<int>("scope");
    QTest::addColumn<bool>("all_models");
    QTest::addColumn<bool>("expected");
    const int collection = int(DuplicateScope::collection);
    const int deck = int(DuplicateScope::deck);
    const int root = int(DuplicateScope::deck_root);
    QTest::newRow("same") << "決定" << "Model" << "A" << "決定" << "Model" << "B" << collection
                          << false << true;
    QTest::newRow("nfc") << QString::fromUtf8("が") << "Model" << "A" << QString::fromUtf8("が")
                         << "Model" << "A" << collection << false << true;
    QTest::newRow("other word") << "a" << "Model" << "A" << "b" << "Model" << "A" << collection
                                << false << false;
    QTest::newRow("word case") << "A" << "Model" << "A" << "a" << "Model" << "A" << collection
                               << false << false;
    QTest::newRow("model case") << "a" << "MODEL" << "A" << "a" << "model" << "A" << collection
                                << false << true;
    QTest::newRow("other model") << "a" << "M1" << "A" << "a" << "M2" << "A" << collection << false
                                 << false;
    QTest::newRow("all models") << "a" << "M1" << "A" << "a" << "M2" << "A" << collection << true
                                << true;
    QTest::newRow("deck case") << "a" << "M" << "Japanese" << "a" << "M" << "JAPANESE" << deck
                               << false << true;
    QTest::newRow("deck child") << "a" << "M" << "Japanese::Words" << "a" << "M" << "Japanese"
                                << deck << false << false;
    QTest::newRow("root same") << "a" << "M" << "japanese" << "a" << "M" << "Japanese::Words"
                               << root << false << true;
    QTest::newRow("root child") << "a" << "M" << "JAPANESE::Other" << "a" << "M"
                                << "Japanese::Words" << root << false << true;
    QTest::newRow("root prefix only") << "a" << "M" << "Japanese2" << "a" << "M"
                                      << "Japanese::Words" << root << false << false;
    QTest::newRow("root elsewhere") << "a" << "M" << "Other::Japanese" << "a" << "M"
                                    << "Japanese::Words" << root << false << false;
}

void NoteQueueTest::matching_follows_word_model_and_scope() {
    QFETCH(QString, entry_word);
    QFETCH(QString, entry_type);
    QFETCH(QString, entry_deck);
    QFETCH(QString, word);
    QFETCH(QString, type);
    QFETCH(QString, deck);
    QFETCH(int, scope);
    QFETCH(bool, all_models);
    QFETCH(bool, expected);
    const PendingNote pending{entry_word.toStdString(), entry_type.toStdString(),
                              entry_deck.toStdString(), 1.0};
    QCOMPARE(pending_matches(pending, word.toStdString(), type.toStdString(), deck.toStdString(),
                             DuplicateScope(scope), all_models),
             expected);

    QTemporaryDir data;
    QVERIFY(data.isValid());
    NoteQueue queue(data.path().toStdString());
    queue.add({pending, {}, {}, {}});
    QCOMPARE(queue.contains_match(word.toStdString(), type.toStdString(), deck.toStdString(),
                                  DuplicateScope(scope), all_models),
             expected);
}

// B16: isAnkiConnectReachable starts true here (unknown is tried); an
// unreachable failure clears it, any reply sets it, and the wrapper records
// before the callback runs.
void NoteQueueTest::reachability_follows_every_reply() {
    AnkiReachability reachability;
    QVERIFY(reachability.reachable());
    reachability.record(unreachable_reply());
    QVERIFY(!reachability.reachable());
    reachability.record({false, {}, "model was not found", false});
    QVERIFY(reachability.reachable());
    reachability.record(unreachable_reply());
    reachability.record({true, 6, {}});
    QVERIFY(reachability.reachable());

    std::deque<AnkiConnectResult> replies{unreachable_reply(), {true, 6, {}}};
    const AnkiRequestFunction tracked = track_reachability(
        [&replies](std::string, std::optional<QJsonObject>, AnkiConnectClient::Callback callback) {
            const auto reply = replies.front();
            replies.pop_front();
            callback(reply);
        },
        reachability);
    std::vector<bool> seen;
    tracked("version", std::nullopt,
            [&](AnkiConnectResult) { seen.push_back(reachability.reachable()); });
    tracked("version", std::nullopt,
            [&](AnkiConnectResult) { seen.push_back(reachability.reachable()); });
    QCOMPARE(seen, (std::vector<bool>{false, true}));
}

// B8: sendQueuedNotes guard `isAnkiConnectReachable`.
void NoteQueueTest::sending_does_nothing_while_unreachable() {
    SenderFixture f;
    QVERIFY(f.data.isValid());
    f.queue.add(front_note("a"));
    f.reachability.record(unreachable_reply());
    f.sender.send_queued_notes();
    QVERIFY(f.actions.isEmpty());
    QVERIFY(f.sending_changes.empty());
    QCOMPARE(f.queue.notes().size(), std::size_t(1));

    f.reachability.record({true, 6, {}});
    f.sender.send_queued_notes();
    QCOMPARE(f.actions, QStringList{"multi"});
    QVERIFY(f.queue.notes().empty());
}

// B8: the `!queue.isSending` guard and `defer { isSending = false }`.
void NoteQueueTest::a_pass_runs_once_at_a_time_and_reports_it() {
    SenderFixture f;
    QVERIFY(f.data.isValid());
    f.queue.add(front_note("a"));
    f.defer = true;
    f.sender.send_queued_notes();
    QCOMPARE(f.actions, QStringList{"multi"});
    QVERIFY(f.sender.is_sending());
    QCOMPARE(f.sending_changes, std::vector<bool>{true});

    f.sender.send_queued_notes();
    QCOMPARE(f.actions, QStringList{"multi"});

    QVERIFY(f.pending);
    std::exchange(f.pending, {})(multi_success());
    QVERIFY(!f.sender.is_sending());
    QCOMPARE(f.sending_changes, (std::vector<bool>{true, false}));
    QVERIFY(f.queue.notes().empty());
}

// B9: the `tried` loop takes the first untried entry each time.
void NoteQueueTest::a_pass_sends_entries_added_during_it_and_tries_each_once() {
    SenderFixture f;
    QVERIFY(f.data.isValid());
    f.queue.add(front_note("a", {}, 1.0));
    f.queue.add(front_note("b", {}, 2.0));
    f.replies = {{false, {}, "model was not found", false}, multi_success(), multi_success()};
    bool added = false;
    f.on_request = [&] {
        if (!added) {
            added = true;
            f.queue.add(front_note("c", {}, 3.0));
        }
    };
    f.sender.send_queued_notes();
    QCOMPARE(f.sent_words(), (QStringList{"a", "b", "c"}));
    QCOMPARE(f.queued_words(), std::vector<std::string>{"a"});
    QCOMPARE(f.queue.notes().front().last_error, std::optional<std::string>("model was not found"));
    QVERIFY(!f.sender.is_sending());
}

// B10: send(_:), ankiConnectAction and duplicateOptions with allowDupes.
void NoteQueueTest::an_entry_is_one_multi_request_data() {
    QTest::addColumn<bool>("full");
    QTest::newRow("key, tags, deck root, all models") << true;
    QTest::newRow("no key, no tags, collection") << false;
}

void NoteQueueTest::an_entry_is_one_multi_request() {
    QFETCH(bool, full);
    SenderFixture f;
    QVERIFY(f.data.isValid());
    QVERIFY(put_media(f.root, "hoshi_audio_1.mp3", "abc"));
    QVERIFY(put_media(f.root, "unrelated.png", "u"));
    QueuedNote entry{{"word", "Japanese", "Root::Child", 5.0},
                     {{"Front", "word"}, {"Audio", "[sound:hoshi_audio_1.mp3]"}},
                     full ? std::vector<std::string>{"t1", "t2"} : std::vector<std::string>{},
                     {}};
    f.queue.add(entry);
    if (full) {
        f.settings.allow_dupes = true;
        f.settings.transport->duplicate_scope = DuplicateScope::deck_root;
        f.settings.transport->check_all_models = true;
        f.settings.transport->api_key = "secret";
    } else {
        f.settings.transport->api_key = "";
    }
    // The pending note keeps its own deck and model; the settings only give
    // the options.
    f.settings.selected_deck = "Elsewhere";
    f.settings.selected_note_type = "Basic";
    f.sender.send_queued_notes();

    QCOMPARE(f.actions, QStringList{"multi"});
    QVERIFY(f.params.front());
    const QString key = full ? QStringLiteral("secret") : QString();
    QJsonObject options{{"allowDuplicate", full}, {"duplicateScope", full ? "deck" : "collection"}};
    if (full) {
        options.insert(
            "duplicateScopeOptions",
            QJsonObject{{"deckName", "Root"}, {"checkChildren", true}, {"checkAllModels", true}});
    }
    QJsonObject note_json{
        {"deckName", "Root::Child"},
        {"modelName", "Japanese"},
        {"fields", QJsonObject{{"Front", "word"}, {"Audio", "[sound:hoshi_audio_1.mp3]"}}},
        {"options", options}};
    if (full) {
        note_json.insert("tags", QJsonArray{"t1", "t2"});
    }
    const QJsonObject expected{
        {"actions",
         QJsonArray{
             action("storeMediaFile", {{"filename", "hoshi_audio_1.mp3"}, {"data", "YWJj"}}, key),
             action("addNote", {{"note", note_json}}, key)}}};
    QCOMPARE(*f.params.front(), expected);
}

// B11: send(_:) reads `as? [[String: Any]] ?? []` and the first string error;
// ankiConnectRequest throws on a top-level error string.
void NoteQueueTest::reply_errors_follow_the_multi_results_data() {
    QTest::addColumn<bool>("ok");
    QTest::addColumn<QJsonValue>("result");
    QTest::addColumn<QString>("error");
    QTest::addColumn<QString>("expected_error");
    QTest::newRow("second action error")
        << true
        << QJsonValue(QJsonArray{QJsonObject{{"result", 1}, {"error", QJsonValue::Null}},
                                 QJsonObject{{"result", QJsonValue::Null}, {"error", "boom"}},
                                 QJsonObject{{"error", "later"}}})
        << QString() << "boom";
    QTest::newRow("top-level error") << false << QJsonValue() << "bad request" << "bad request";
    QTest::newRow("null errors") << true
                                 << QJsonValue(QJsonArray{
                                        QJsonObject{{"result", 1}, {"error", QJsonValue::Null}}})
                                 << QString() << QString();
    QTest::newRow("non-string error")
        << true << QJsonValue(QJsonArray{QJsonObject{{"error", 5}}}) << QString() << QString();
    QTest::newRow("non-array result") << true << QJsonValue(5) << QString() << QString();
    QTest::newRow("array of non-objects")
        << true << QJsonValue(QJsonArray{"error"}) << QString() << QString();
}

void NoteQueueTest::reply_errors_follow_the_multi_results() {
    QFETCH(bool, ok);
    QFETCH(QJsonValue, result);
    QFETCH(QString, error);
    QFETCH(QString, expected_error);
    SenderFixture f;
    QVERIFY(f.data.isValid());
    f.queue.add(front_note("a"));
    f.replies = {{ok, result, error.toStdString(), false}};
    f.sender.send_queued_notes();
    QCOMPARE(f.actions, QStringList{"multi"});
    if (expected_error.isEmpty()) {
        QVERIFY(f.queue.notes().empty());
    } else {
        QCOMPARE(f.queue.notes().size(), std::size_t(1));
        QCOMPARE(f.queue.notes().front().last_error,
                 std::optional<std::string>(expected_error.toStdString()));
    }
    QVERIFY(f.reachability.reachable());
}

// B12: success removes the entry and its files (send(_:) removes every file
// it uploaded), and the word joins the saved words as Niratan's addWord.
void NoteQueueTest::a_sent_entry_is_removed_with_its_media_and_its_word_saved() {
    SenderFixture f;
    QVERIFY(f.data.isValid());
    QVERIFY(put_media(f.root, "own.png", "o"));
    QVERIFY(put_media(f.root, "kept.png", "k"));
    f.queue.add(front_note("決定", {{"P", "<img src=\"own.png\">"}}));
    f.sender.send_queued_notes();
    QVERIFY(f.queue.notes().empty());
    QVERIFY(NoteQueue(f.root).notes().empty());
    QVERIFY(!std::filesystem::exists(f.root / "anki_media_queue" / "own.png"));
    QVERIFY(std::filesystem::exists(f.root / "anki_media_queue" / "kept.png"));
    QCOMPARE(load_saved_words(f.root), std::set<std::string>{"決定"});
}

// B13: the "duplicate" catch calls removeQueued; another error only marks.
void NoteQueueTest::a_duplicate_error_discards_the_entry() {
    SenderFixture f;
    QVERIFY(f.data.isValid());
    QVERIFY(put_media(f.root, "shared.mp3", "s"));
    QVERIFY(put_media(f.root, "own.png", "o"));
    f.queue.add(front_note("a", {{"A", "[sound:shared.mp3]"}, {"P", "own.png"}}, 1.0));
    f.queue.add(front_note("b", {{"A", "[sound:shared.mp3]"}}, 2.0));
    f.queue.add(front_note("c", {}, 3.0));
    f.replies = {
        {true,
         QJsonArray{QJsonObject{{"error", "cannot create note because it is a duplicate"}}},
         {}},
        {false, {}, "Duplicate note", false},
        multi_success()};
    f.sender.send_queued_notes();
    QCOMPARE(f.sent_words(), (QStringList{"a", "b", "c"}));
    QCOMPARE(f.queued_words(), std::vector<std::string>{"b"});
    QCOMPARE(f.queue.notes().front().last_error, std::optional<std::string>("Duplicate note"));
    QVERIFY(std::filesystem::exists(f.root / "anki_media_queue" / "shared.mp3"));
    QVERIFY(!std::filesystem::exists(f.root / "anki_media_queue" / "own.png"));
    QCOMPARE(load_saved_words(f.root), std::set<std::string>{"c"});
}

// B14: the generic catch marks AnkiConnect unreachable and breaks.
void NoteQueueTest::an_unreachable_failure_stops_the_pass() {
    SenderFixture f;
    QVERIFY(f.data.isValid());
    f.settings.transport->force_sync = true;
    f.queue.add(front_note("a", {}, 1.0));
    f.queue.add(front_note("b", {}, 2.0));
    f.replies = {unreachable_reply()};
    f.sender.send_queued_notes();
    QCOMPARE(f.actions, QStringList{"multi"});
    QVERIFY(!f.reachability.reachable());
    QCOMPARE(f.queue.notes(),
             (std::vector<QueuedNote>{front_note("a", {}, 1.0), front_note("b", {}, 2.0)}));
    QVERIFY(!f.sender.is_sending());
    QCOMPARE(f.sending_changes, (std::vector<bool>{true, false}));
}

// B15: `guard hasSent`, then syncAnkiConnect when forceSync.
void NoteQueueTest::a_pass_that_sent_syncs_when_forced_data() {
    QTest::addColumn<bool>("force_sync");
    QTest::addColumn<bool>("sent");
    QTest::addColumn<QStringList>("expected");
    QTest::newRow("sent, forced") << true << true << QStringList{"multi", "multi", "sync"};
    QTest::newRow("nothing sent, forced") << true << false << QStringList{"multi", "multi"};
    QTest::newRow("sent, not forced") << false << true << QStringList{"multi", "multi"};
}

void NoteQueueTest::a_pass_that_sent_syncs_when_forced() {
    QFETCH(bool, force_sync);
    QFETCH(bool, sent);
    QFETCH(QStringList, expected);
    SenderFixture f;
    QVERIFY(f.data.isValid());
    f.settings.transport->force_sync = force_sync;
    f.queue.add(front_note("a", {}, 1.0));
    f.queue.add(front_note("b", {}, 2.0));
    const AnkiConnectResult error{false, {}, "model was not found", false};
    f.replies = {error, sent ? multi_success() : error};
    f.sender.send_queued_notes();
    QCOMPARE(f.actions, expected);
}

QTEST_GUILESS_MAIN(NoteQueueTest)
#include "tst_note_queue.moc"
