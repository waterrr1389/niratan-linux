// SPDX-License-Identifier: GPL-3.0-or-later

#include "services/dictionary/popup_entries.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

#include <string>
#include <vector>

using niratan::dictionary::FrequencyGroup;
using niratan::dictionary::FrequencyValue;
using niratan::dictionary::GlossaryEntry;
using niratan::dictionary::lookup_entries_json;
using niratan::dictionary::LookupEntry;
using niratan::dictionary::PitchGroup;
using niratan::dictionary::TraceStep;

namespace {

QJsonArray expected(const char* json) {
    const QJsonDocument document = QJsonDocument::fromJson(QByteArray(json));
    return document.array();
}

TraceStep step(const char* name, const char* description) {
    return TraceStep{name, description};
}

}  // namespace

class PopupEntriesTest : public QObject {
    Q_OBJECT

   private slots:
    void a_full_entry_has_every_popup_field();
    void pitches_keep_the_first_of_each_duplicate();
    void rules_split_on_single_spaces();
};

void PopupEntriesTest::a_full_entry_has_every_popup_field() {
    LookupEntry entry;
    entry.expression = "decide";
    entry.reading = "decide";
    entry.matched = "decided";
    entry.rules = "v vt";
    entry.traces = {{step("past", "Simple past"), step("polite", "Polite")}};
    entry.glossaries = {{"Probe", "[\"to make up one's mind\"]", "n", "common"}};
    entry.frequencies = {{"freq", {{1200, "1200"}, {-1, ""}}}};
    entry.pitches = {{"pitch", {0, 1}, {{"a", {"🇺🇸"}}, {"b", {}}}}};

    const QJsonArray actual = lookup_entries_json({entry});
    const QJsonArray want = expected(R"([
                 {
                   "expression": "decide",
                   "reading": "decide",
                   "matched": "decided",
                   "deinflectionTrace": [
                     {"name": "polite", "description": "Polite"},
                     {"name": "past", "description": "Simple past"}
                   ],
                   "deinflectionTraces": [[
                     {"name": "polite", "description": "Polite"},
                     {"name": "past", "description": "Simple past"}
                   ]],
                   "glossaries": [{
                     "dictionary": "Probe",
                     "content": "[\"to make up one's mind\"]",
                     "definitionTags": "n",
                     "termTags": "common"
                   }],
                   "frequencies": [{
                     "dictionary": "freq",
                     "frequencies": [
                       {"value": 1200, "displayValue": "1200"},
                       {"value": -1, "displayValue": ""}
                     ]
                   }],
                   "pitches": [{
                     "dictionary": "pitch",
                     "pitchPositions": [0, 1],
                     "transcriptions": [{"ipa": "a", "tags": ["🇺🇸"]}, {"ipa": "b", "tags": []}]
                   }],
                   "rules": ["v", "vt"]
                 }
               ])");
    QCOMPARE(actual, want);
}

void PopupEntriesTest::pitches_keep_the_first_of_each_duplicate() {
    LookupEntry entry;
    // The same IPA with other tags is another transcription.
    entry.pitches = {{"p",
                      {0, 1, 1, 2, 0},
                      {{"x", {}}, {"y", {"🇺🇸"}}, {"x", {}}, {"y", {"🇬🇧"}}, {"y", {"🇺🇸"}}}}};

    const QJsonObject pitch = lookup_entries_json({entry})
                                  .first()
                                  .toObject()
                                  .value("pitches")
                                  .toArray()
                                  .first()
                                  .toObject();
    const QJsonArray positions = pitch.value("pitchPositions").toArray();
    const QJsonArray transcriptions = pitch.value("transcriptions").toArray();

    QCOMPARE(positions.size(), 3);
    QCOMPARE(positions.at(0).toInt(), 0);
    QCOMPARE(positions.at(1).toInt(), 1);
    QCOMPARE(positions.at(2).toInt(), 2);
    QCOMPARE(transcriptions, expected(R"([{"ipa": "x", "tags": []},
                                           {"ipa": "y", "tags": ["🇺🇸"]},
                                           {"ipa": "y", "tags": ["🇬🇧"]}])"));
}

void PopupEntriesTest::rules_split_on_single_spaces() {
    LookupEntry entry;
    entry.rules = "  a  b ";

    const QJsonArray rules =
        lookup_entries_json({entry}).first().toObject().value("rules").toArray();

    QCOMPARE(rules.size(), 2);
    QCOMPARE(rules.at(0).toString(), QString("a"));
    QCOMPARE(rules.at(1).toString(), QString("b"));
}

QTEST_APPLESS_MAIN(PopupEntriesTest)
#include "tst_popup_entries.moc"
