// SPDX-License-Identifier: GPL-3.0-or-later
//
// The term dictionary list the popup's mining add uses.

#include "services/dictionary/term_dictionaries.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

#include <filesystem>
#include <string>
#include <utility>

#include "../viewmodels/data_root.h"
#include "models/dictionary/dictionary_config.h"
#include "services/profiles/profile_repository.h"
#include "services/storage/app_paths.h"

using niratan::anki::DictionaryCategory;
using niratan::anki::TermDictionary;
namespace {

QJsonObject entry(const QString& file_name, int order,
                  const QJsonValue& category = QJsonValue::Null, bool is_enabled = true) {
    QJsonObject object{{"fileName", file_name}, {"isEnabled", is_enabled}, {"order", order}};
    object.insert("category", category);
    return object;
}

QJsonObject config(const QJsonArray& terms) {
    return {{"termDictionaries", terms},
            {"frequencyDictionaries", QJsonArray{}},
            {"pitchDictionaries", QJsonArray{}}};
}

bool write_document(const std::filesystem::path& path, const QByteArray& bytes) {
    QFile file(QString::fromStdString(path.string()));
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

bool write_config(const std::filesystem::path& path, const QJsonObject& document) {
    return write_document(path, QJsonDocument(document).toJson(QJsonDocument::Compact));
}

// A stored dictionary is readable only when it has a decodable index.json.
std::filesystem::path make_dictionary(const std::filesystem::path& base, const char* name) {
    const auto directory = base / name;
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    const QJsonObject index{
        {"title", QString::fromUtf8(name)},
        {"format", 3},
        {"revision", "1"},
        {"isUpdatable", false},
        {"indexUrl", ""},
        {"downloadUrl", ""},
    };
    write_document(directory / "index.json", QJsonDocument(index).toJson(QJsonDocument::Compact));
    return directory;
}

QString title(const TermDictionary& dictionary) {
    return QString::fromStdString(dictionary.title);
}

}  // namespace

class TermDictionariesTest : public QObject {
    Q_OBJECT

   private slots:
    void active_profile_orders_the_shared_term_dictionaries();
};

void TermDictionariesTest::active_profile_orders_the_shared_term_dictionaries() {
    niratan::test::TempDataRoot data;
    QVERIFY(data.isValid());
    const auto dictionaries =
        niratan::storage::dictionary_type_directory(niratan::dictionary::DictionaryType::term);
    make_dictionary(dictionaries, "A");
    make_dictionary(dictionaries, "B");
    niratan::profiles::ProfileRepository profiles(niratan::storage::data_root());
    const auto initial_id = profiles.active_profile().id;
    const auto initial = profiles.profile_directory(initial_id);
    QVERIFY(initial);
    QVERIFY(std::filesystem::create_directories(*initial) ||
            std::filesystem::is_directory(*initial));
    QVERIFY(write_config(*initial / "dictionary_config.json",
                         config({entry("B", 0, "monolingual", false), entry("A", 1, "exclude")})));
    const auto copy =
        profiles.create_profile("Other", niratan::profiles::ContentLanguage::japanese, initial_id);
    QVERIFY(copy.profile);
    const auto other = profiles.profile_directory(copy.profile->id);
    QVERIFY(other);
    QVERIFY(write_config(*other / "dictionary_config.json",
                         config({entry("A", 0, "bilingual"), entry("B", 1, "none")})));

    QVERIFY(!profiles.set_active_profile(initial_id));
    const auto first = niratan::dictionary::active_term_dictionaries(profiles);
    QCOMPARE(first.size(), std::size_t(2));
    QCOMPARE(title(first.at(0)), QStringLiteral("B"));
    QCOMPARE(first.at(0).category, DictionaryCategory::monolingual);
    QCOMPARE(title(first.at(1)), QStringLiteral("A"));
    QCOMPARE(first.at(1).category, DictionaryCategory::exclude);
    QVERIFY(!profiles.set_active_profile(copy.profile->id));
    const auto second = niratan::dictionary::active_term_dictionaries(profiles);
    QCOMPARE(second.size(), std::size_t(2));
    QCOMPARE(title(second.at(0)), QStringLiteral("A"));
    QCOMPARE(second.at(0).category, DictionaryCategory::bilingual);
    QCOMPARE(title(second.at(1)), QStringLiteral("B"));
    QCOMPARE(second.at(1).category, DictionaryCategory::none);
}

QTEST_APPLESS_MAIN(TermDictionariesTest)
#include "tst_term_dictionaries.moc"
