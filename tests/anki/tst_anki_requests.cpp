// SPDX-License-Identifier: GPL-3.0-or-later

#include "services/anki/anki_requests.h"

#include <QJsonArray>
#include <QJsonValue>
#include <QTest>

#include <string>
#include <vector>

using niratan::anki::AddNoteOutcome;
using niratan::anki::AnkiConnectResult;
using niratan::anki::CanAddVerdict;
using niratan::anki::DuplicateScope;
using niratan::anki::parse_add_note_result;
using niratan::anki::parse_can_add_result;
using niratan::anki::parse_find_notes_result;
using niratan::anki::parse_media_dir_path_result;
using niratan::anki::parse_string_array_result;
using niratan::anki::Request;

namespace {

AnkiConnectResult ok_result(QJsonValue value) {
    AnkiConnectResult result;
    result.ok = true;
    result.result = std::move(value);
    return result;
}

AnkiConnectResult failed_result(std::string error) {
    AnkiConnectResult result;
    result.ok = false;
    result.error = std::move(error);
    return result;
}

QJsonObject can_add_note(const Request& request) {
    if (!request.params.has_value()) {
        return {};
    }
    const QJsonArray notes = request.params->value("notes").toArray();
    if (notes.isEmpty()) {
        return {};
    }
    return notes.at(0).toObject();
}

QJsonObject can_add_options(DuplicateScope scope, bool check_all_models) {
    const Request request = niratan::anki::can_add_notes_request(
        "日本語::語彙::N1", "Lapis", "Expression", "決定", scope, check_all_models);
    return can_add_note(request).value("options").toObject();
}

}  // namespace

class AnkiRequestsTest : public QObject {
    Q_OBJECT

   private slots:
    void b7_can_add_note_has_exactly_four_members();

    void b8_duplicate_options_follow_the_scope();

    void b9_gui_browse_query_keeps_positive_distinct_ids();

    void b10_add_note_returns_a_positive_number_id();
    void b10_add_note_unusable_results_carry_no_id();
    void b10_add_note_request_error_is_distinguishable();

    void b11_find_notes_reads_numbers_and_decimal_strings();
    void b11_find_notes_drops_invalid_and_non_positive_ids();
    void b11_find_notes_failure_is_distinct_from_an_empty_list();

    void note_ids_above_double_precision_remain_exact();

    void b12_can_add_reads_the_first_boolean();
    void b12_can_add_indeterminate_shapes();

    void b17_deck_and_model_names_need_a_string_array();

    void b19_media_dir_path_needs_a_string();
};

void AnkiRequestsTest::b7_can_add_note_has_exactly_four_members() {
    const Request request = niratan::anki::can_add_notes_request(
        "日本語::語彙", "Lapis", "Expression", "決定", DuplicateScope::collection, false);
    QVERIFY(request.params.has_value());
    QCOMPARE(request.params->size(), 1);
    const QJsonArray notes = request.params->value("notes").toArray();
    QCOMPARE(notes.size(), 1);

    const QJsonObject note = notes.at(0).toObject();
    QCOMPARE(note.size(), 4);
    QVERIFY(note.contains("deckName"));
    QVERIFY(note.contains("modelName"));
    QVERIFY(note.contains("fields"));
    QVERIFY(note.contains("options"));
    QCOMPARE(note.value("deckName").toString(), QString("日本語::語彙"));
    QCOMPARE(note.value("modelName").toString(), QString("Lapis"));

    const QJsonObject fields = note.value("fields").toObject();
    QCOMPARE(fields.size(), 1);
    QCOMPARE(fields.value("Expression").toString(), QString("決定"));
}

void AnkiRequestsTest::b8_duplicate_options_follow_the_scope() {
    QCOMPARE(can_add_options(DuplicateScope::collection, false),
             (QJsonObject{{"duplicateScope", "collection"}}));
    QCOMPARE(can_add_options(DuplicateScope::deck, false),
             (QJsonObject{{"duplicateScope", "deck"}}));
    QCOMPARE(can_add_options(DuplicateScope::deck_root, false),
             (QJsonObject{{"duplicateScope", "deck"},
                          {"duplicateScopeOptions",
                           QJsonObject{{"deckName", "日本語"}, {"checkChildren", true}}}}));
    QCOMPARE(can_add_options(DuplicateScope::collection, true),
             (QJsonObject{{"duplicateScope", "collection"},
                          {"duplicateScopeOptions", QJsonObject{{"checkAllModels", true}}}}));
    QCOMPARE(can_add_options(DuplicateScope::deck_root, true),
             (QJsonObject{{"duplicateScope", "deck"},
                          {"duplicateScopeOptions",
                           QJsonObject{{"deckName", "日本語"},
                                       {"checkChildren", true},
                                       {"checkAllModels", true}}}}));
}

void AnkiRequestsTest::b9_gui_browse_query_keeps_positive_distinct_ids() {
    const auto request = niratan::anki::gui_browse_request({0, 7, -2, 7, 11, 11, 3});
    QVERIFY(request.has_value());
    QCOMPARE(request->action, std::string("guiBrowse"));
    QVERIFY(request->params.has_value());
    QCOMPARE(*request->params, (QJsonObject{{"query", "nid:7,11,3"}}));
}

void AnkiRequestsTest::b10_add_note_returns_a_positive_number_id() {
    const AddNoteOutcome outcome = parse_add_note_result(ok_result(QJsonValue(1493872489123LL)));
    QVERIFY(outcome.note_id.has_value());
    QCOMPARE(*outcome.note_id, std::int64_t{1493872489123LL});
    QVERIFY(!outcome.request_failed);
    QVERIFY(outcome.error.empty());

    // A fractional ID truncates toward zero.
    const AddNoteOutcome fractional = parse_add_note_result(ok_result(QJsonValue(9.9)));
    QVERIFY(fractional.note_id.has_value());
    QCOMPARE(*fractional.note_id, std::int64_t{9});
}

void AnkiRequestsTest::b10_add_note_unusable_results_carry_no_id() {
    const QJsonValue unusable[] = {
        QJsonValue(),                        // missing result
        QJsonValue(QJsonValue::Null),        // null
        QJsonValue(0),                       // zero
        QJsonValue(-5),                      // negative
        QJsonValue(-0.5),                    // truncates to zero
        QJsonValue(QString("123")),          // string
        QJsonValue(true),                    // boolean
        QJsonValue(QJsonObject{{"id", 1}}),  // object
    };
    for (const QJsonValue& value : unusable) {
        const AddNoteOutcome outcome = parse_add_note_result(ok_result(value));
        QVERIFY(!outcome.note_id.has_value());
        QVERIFY(!outcome.request_failed);
        QVERIFY(outcome.error.empty());
    }
    // A control: a usable result does carry an ID, so the drops above are
    // decisions rather than an empty parser.
    QVERIFY(parse_add_note_result(ok_result(QJsonValue(1))).note_id.has_value());
}

void AnkiRequestsTest::b10_add_note_request_error_is_distinguishable() {
    const AddNoteOutcome outcome = parse_add_note_result(failed_result("cannot create note"));
    QVERIFY(!outcome.note_id.has_value());
    QVERIFY(outcome.request_failed);
    QCOMPARE(outcome.error, std::string("cannot create note"));
}

void AnkiRequestsTest::b11_find_notes_reads_numbers_and_decimal_strings() {
    const QJsonArray values{1, QJsonValue(QString("2")), 3.9, QJsonValue(QString("+4")),
                            QJsonValue(QString("007"))};
    const auto ids = parse_find_notes_result(ok_result(values));
    QVERIFY(ids.has_value());
    QCOMPARE(*ids, (std::vector<std::int64_t>{1, 2, 3, 4, 7}));

    const auto extremes =
        parse_find_notes_result(ok_result(QJsonArray{QJsonValue(QString("9223372036854775807"))}));
    QVERIFY(extremes.has_value());
    QCOMPARE(*extremes, (std::vector<std::int64_t>{9223372036854775807LL}));
}

void AnkiRequestsTest::b11_find_notes_drops_invalid_and_non_positive_ids() {
    const QJsonArray values{
        0,
        -1,
        QJsonValue(QString("-2")),
        QJsonValue(QString("0")),
        QJsonValue(QString()),
        QJsonValue(QString(" 5")),
        QJsonValue(QString("5x")),
        QJsonValue(QString("9223372036854775808")),
        QJsonValue(true),
        QJsonValue(QJsonValue::Null),
        QJsonValue(QJsonObject{{"id", 3}}),
        QJsonValue(QJsonArray{4}),
        5,
        QJsonValue(QString("5")),
        5.0,
    };
    const auto ids = parse_find_notes_result(ok_result(values));
    QVERIFY(ids.has_value());
    QCOMPARE(*ids, (std::vector<std::int64_t>{5}));
}

void AnkiRequestsTest::b11_find_notes_failure_is_distinct_from_an_empty_list() {
    QVERIFY(!parse_find_notes_result(ok_result(QJsonValue())).has_value());
    QVERIFY(!parse_find_notes_result(ok_result(QJsonValue(QJsonValue::Null))).has_value());
    QVERIFY(!parse_find_notes_result(ok_result(QJsonValue(12))).has_value());
    QVERIFY(!parse_find_notes_result(ok_result(QJsonValue(QString("[1]")))).has_value());
    QVERIFY(!parse_find_notes_result(failed_result("boom")).has_value());

    // An empty array is a successful lookup with no match, not a failure.
    const auto empty = parse_find_notes_result(ok_result(QJsonArray{}));
    QVERIFY(empty.has_value());
    QVERIFY(empty->empty());

    // A control: an array is read, so the possible failure above is a shape
    // decision.
    const auto one = parse_find_notes_result(ok_result(QJsonArray{1}));
    QVERIFY(one.has_value());
    QCOMPARE(*one, (std::vector<std::int64_t>{1}));
}

void AnkiRequestsTest::note_ids_above_double_precision_remain_exact() {
    constexpr std::int64_t id = 9007199254740993LL;
    const auto added = parse_add_note_result(ok_result(QJsonValue::fromJson("9007199254740993")));
    const auto found = parse_find_notes_result(
        ok_result(QJsonValue::fromJson("[9007199254740992,9007199254740993]")));
    QCOMPARE(added.note_id, std::optional(id));
    QCOMPARE(found, std::optional(std::vector<std::int64_t>{id - 1, id}));
}

void AnkiRequestsTest::b12_can_add_reads_the_first_boolean() {
    const QJsonArray can_add{
        QJsonObject{{"canAdd", true}, {"error", QJsonValue::Null}},
    };
    QCOMPARE(parse_can_add_result(ok_result(can_add)), CanAddVerdict::can_add);

    const QJsonArray cannot_add{QJsonObject{{"canAdd", false}}};
    QCOMPARE(parse_can_add_result(ok_result(cannot_add)), CanAddVerdict::cannot_add);

    // Only the first element is read.
    const QJsonArray mixed{QJsonObject{{"canAdd", false}}, QJsonObject{{"canAdd", true}}};
    QCOMPARE(parse_can_add_result(ok_result(mixed)), CanAddVerdict::cannot_add);
}

void AnkiRequestsTest::b12_can_add_indeterminate_shapes() {
    const QJsonValue shapes[] = {
        QJsonValue(),                                             // missing result
        QJsonValue(QJsonValue::Null),                             // null
        QJsonValue(QJsonObject{{"canAdd", true}}),                // not an array
        QJsonValue(QJsonArray{true}),                             // first is not an object
        QJsonValue(QJsonArray{QJsonObject{}}),                    // no canAdd
        QJsonValue(QJsonArray{QJsonObject{{"canAdd", 1}}}),       // number
        QJsonValue(QJsonArray{QJsonObject{{"canAdd", "true"}}}),  // string
        QJsonValue(QJsonArray{}),                                 // empty array
    };
    for (const QJsonValue& value : shapes) {
        QCOMPARE(parse_can_add_result(ok_result(value)), CanAddVerdict::indeterminate);
    }
    QCOMPARE(parse_can_add_result(failed_result("boom")), CanAddVerdict::indeterminate);
    // A control: a Boolean in the first element is read, not ignored.
    QCOMPARE(parse_can_add_result(ok_result(QJsonArray{QJsonObject{{"canAdd", true}}})),
             CanAddVerdict::can_add);
}

void AnkiRequestsTest::b17_deck_and_model_names_need_a_string_array() {
    const auto names =
        parse_string_array_result(ok_result(QJsonArray{QString("Default"), QString("日本語")}));
    QVERIFY(names.has_value());
    QCOMPARE(*names, (std::vector<std::string>{"Default", "日本語"}));

    const auto empty = parse_string_array_result(ok_result(QJsonArray{}));
    QVERIFY(empty.has_value());
    QVERIFY(empty->empty());

    QVERIFY(!parse_string_array_result(ok_result(QJsonArray{QString("a"), 1})).has_value());
    QVERIFY(!parse_string_array_result(ok_result(QJsonObject{{"a", 1}})).has_value());
    QVERIFY(!parse_string_array_result(ok_result(QJsonValue(QString("a")))).has_value());
    QVERIFY(!parse_string_array_result(ok_result(QJsonValue())).has_value());
}

void AnkiRequestsTest::b19_media_dir_path_needs_a_string() {
    const auto path = parse_media_dir_path_result(
        ok_result(QJsonValue(QString("/home/u/.local/share/Anki2/User 1/collection.media"))));
    QVERIFY(path.has_value());
    QCOMPARE(*path, std::string("/home/u/.local/share/Anki2/User 1/collection.media"));

    QVERIFY(!parse_media_dir_path_result(ok_result(QJsonValue(1))).has_value());
    QVERIFY(!parse_media_dir_path_result(ok_result(QJsonValue(QJsonValue::Null))).has_value());
    QVERIFY(!parse_media_dir_path_result(ok_result(QJsonArray{QString("/tmp")})).has_value());
    QVERIFY(!parse_media_dir_path_result(ok_result(QJsonValue())).has_value());
    QVERIFY(!parse_media_dir_path_result(failed_result("boom")).has_value());
}

QTEST_APPLESS_MAIN(AnkiRequestsTest)
#include "tst_anki_requests.moc"
