// SPDX-License-Identifier: GPL-3.0-or-later
//
// Models/Dictionary.swift: DictionaryIndex, shouldOfferUpdate and
// updateCapableIndex; script/test_dictionary_reorder.swift.

#include "models/dictionary/dictionary_index.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

#include <limits>

using namespace niratan::dictionary;

class DictionaryIndexTest : public QObject {
    Q_OBJECT

   private slots:
    void decode_requires_the_swift_fields_and_preserves_values() {
        const QJsonObject sample{{"title", "辞書"},     {"format", 3},
                                 {"revision", "1"},     {"isUpdatable", false},
                                 {"indexUrl", "index"}, {"downloadUrl", ""}};
        for (const auto& key : sample.keys()) {
            auto invalid = sample;
            invalid.remove(key);
            QVERIFY(!decode_dictionary_index(QJsonDocument(invalid).toJson()));
            invalid = sample;
            invalid.insert(key, QJsonValue::Null);
            QVERIFY(!decode_dictionary_index(QJsonDocument(invalid).toJson()));
        }
        auto fraction = sample;
        fraction.insert("format", 3.5);
        QVERIFY(!decode_dictionary_index(QJsonDocument(fraction).toJson()));
        QVERIFY(!decode_dictionary_index("[]"));
        auto extra = sample;
        extra.insert("extra", false);
        const auto decoded = decode_dictionary_index(QJsonDocument(extra).toJson());
        QVERIFY(decoded);
        QCOMPARE(*decoded, (DictionaryIndex{"辞書", 3, "1", false, "index", ""}));
        QCOMPARE(QJsonDocument::fromJson(encode_dictionary_index(*decoded)).object(), sample);
    }

    void revisions_compare_as_exact_strings() {
        QVERIFY(!should_offer_update("10", "10"));
        QVERIFY(should_offer_update("10", "9"));
        QVERIFY(should_offer_update("1", "01"));
    }

    void format_accepts_only_int64_json_numbers() {
        const auto decode = [](const QByteArray& format) {
            return decode_dictionary_index(
                "{\"title\":\"T\",\"format\":" + format +
                ",\"revision\":\"\",\"isUpdatable\":false,\"indexUrl\":\"\",\"downloadUrl\":\"\"}");
        };
        const auto maximum = decode("9223372036854775807");
        QVERIFY(maximum);
        QCOMPARE(maximum->format, std::numeric_limits<std::int64_t>::max());
        const auto minimum = decode("-9223372036854775808");
        QVERIFY(minimum);
        QCOMPARE(minimum->format, std::numeric_limits<std::int64_t>::min());
        QVERIFY(!decode("9223372036854775808"));
        QVERIFY(!decode("-9223372036854775809"));
        QVERIFY(!decode("\"3\""));
    }

    void local_url_wins_and_recommendation_matches_folded_title() {
        const std::vector<DictionaryRecommendation> recommendations{
            {"wrong-type", "ÉDICT 辞書", DictionaryType::pitch, "pitch", {}},
            {"direct-only", "ÉDICT 辞書", DictionaryType::term, {}, "direct"},
            {"match", "ÉDICT 辞書", DictionaryType::term, "term", {}},
            {"later", "ÉDICT 辞書", DictionaryType::term, "later", "later-zip"},
        };
        DictionaryIndex local{"  edict　 辞書 [2026-07-01] ", 3, "old", false, " \tlocal ", "zip"};
        auto resolved = update_capable_index(local, DictionaryType::term, recommendations);
        QVERIFY(resolved);
        QCOMPARE(*resolved, (DictionaryIndex{local.title, 3, "old", true, "local", "zip"}));
        local.index_url.clear();
        resolved = update_capable_index(local, DictionaryType::term, recommendations);
        QVERIFY(resolved);
        QCOMPARE(*resolved, (DictionaryIndex{local.title, 3, "old", true, "term", ""}));
        QVERIFY(!update_capable_index(local, DictionaryType::kanji, recommendations));
        local.title = "Unrelated";
        QVERIFY(!update_capable_index(local, DictionaryType::term, recommendations));
    }
};

QTEST_APPLESS_MAIN(DictionaryIndexTest)
#include "tst_dictionary_index.moc"
