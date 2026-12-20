// SPDX-License-Identifier: GPL-3.0-or-later

#include "services/dictionary/dictionary_media.h"
#include "services/dictionary/dictionary_query.h"
#include "services/dictionary/dictionary_store.h"
#include "services/dictionary/language_id.h"
#include "services/dictionary/lookup_configuration.h"
#include "services/storage/app_paths.h"
#include "yomitan_fixture.h"

#include <QFile>
#include <QTest>

#include <filesystem>
#include <vector>

using niratan::dictionary::DictionaryInfo;
using niratan::dictionary::DictionaryMediaService;
using niratan::dictionary::DictionaryQueryService;
using niratan::dictionary::DictionaryStore;
using niratan::dictionary::DictionaryType;
using niratan::dictionary::FrequencySortOrder;
using niratan::dictionary::LookupConfiguration;
using niratan::dictionary::MediaStatus;
using niratan::test::minimal_index;
using niratan::test::minimal_term_bank;
using niratan::test::write_bytes;
using niratan::test::write_index;
using niratan::test::write_stored_zip;

namespace {

std::filesystem::path path_in(const QTemporaryDir& root, const char* name) {
    return std::filesystem::path(root.path().toStdString()) / name;
}

}  // namespace

// Kept out of niratan::test: the fixture header opens that namespace, and
// moc would otherwise emit the meta-object inside it.
class DictionaryTest : public QObject {
    Q_OBJECT

   private slots:
    void language_falls_back_to_japanese();
    void imports_and_looks_up();
    void rejects_zip_without_index();
    void media_and_styles_are_available();
    void resolves_popup_media_by_dictionary_and_decoded_path();
    void publishing_bumps_the_content_generation();
    void a_same_title_update_rebuilds_the_media_query();
    void a_type_scan_creates_and_cleans_its_directory();
    void import_writes_each_type_directory();
    void installed_scan_covers_every_type_for_media();
    void query_registers_each_dictionary_type();
    void an_empty_configuration_returns_no_entries();
    void frequency_order_reranks_equal_traces();
    void emphatic_sokuon_collapses_to_the_plain_word();
    void middle_dot_between_katakana_is_ignored();
    void historical_kana_deinflects_to_the_modern_verb();
    void yashinai_deinflects_to_the_verb();
    void katakana_word_is_not_split_by_kana_conversion();
    void pitch_pattern_strings_are_not_positions();
    void ipa_transcriptions_keep_their_tags();
};

void DictionaryTest::language_falls_back_to_japanese() {
    QCOMPARE(niratan::dictionary::normalize_language_id("en"), "en");
    QCOMPARE(niratan::dictionary::normalize_language_id("ja"), "ja");
    QCOMPARE(niratan::dictionary::normalize_language_id("zh"), "ja");
    QCOMPARE(niratan::dictionary::normalize_language_id(""), "ja");
}

void DictionaryTest::imports_and_looks_up() {
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const auto zip = std::filesystem::path(root.path().toStdString()) / "dict.zip";
    write_stored_zip(
        zip, {{"index.json", minimal_index("Probe")}, {"term_bank_1.json", minimal_term_bank()}});

    DictionaryStore store(std::filesystem::path(root.path().toStdString()) / "installed");
    const auto imported = store.import_zip(zip);

    QVERIFY2(imported.ok, imported.error.c_str());
    QCOMPARE(imported.term_count, 1);
    QCOMPARE(imported.directory.filename().string(), std::string("Probe"));
    QVERIFY(std::filesystem::exists(imported.directory / "blobs.bin"));
    QVERIFY(std::filesystem::exists(imported.directory / "phf.table"));
    QVERIFY(std::filesystem::exists(imported.directory / ".hoshidicts_5"));

    DictionaryQueryService service("en", {imported.directory});
    const auto found = service.lookup("decide", 8, 16);
    QVERIFY2(found.ok, found.error.c_str());
    QCOMPARE(found.entries.size(), 1u);
    const niratan::dictionary::LookupEntry& entry = found.entries.front();
    QCOMPARE(entry.expression, std::string("decide"));
    QCOMPARE(entry.reading, std::string("decide"));
    QCOMPARE(entry.rules, std::string("v"));
    QCOMPARE(entry.glossaries.size(), 1u);
    QCOMPARE(entry.glossaries.front().dictionary, std::string("Probe"));
    const std::string expected_glossary = "[\"to make up one's mind\"]";
    QCOMPARE(entry.glossaries.front().content, expected_glossary);
    QCOMPARE(entry.glossaries.front().definition_tags, std::string(""));
    QCOMPARE(entry.glossaries.front().term_tags, std::string(""));
    QVERIFY(entry.frequencies.empty());
    QVERIFY(entry.pitches.empty());
}

void DictionaryTest::rejects_zip_without_index() {
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const auto zip = std::filesystem::path(root.path().toStdString()) / "broken.zip";
    write_stored_zip(zip, {{"term_bank_1.json", minimal_term_bank()}});

    const auto installed = std::filesystem::path(root.path().toStdString()) / "installed";
    DictionaryStore store(installed);
    const auto imported = store.import_zip(zip);

    QVERIFY(!imported.ok);
    QVERIFY(!imported.error.empty());
    QVERIFY(store.installed().empty());
}

void DictionaryTest::media_and_styles_are_available() {
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const auto zip = std::filesystem::path(root.path().toStdString()) / "dict.zip";
    write_stored_zip(zip,
                     {{"index.json", minimal_index("Probe")},
                      {"term_bank_1.json", minimal_term_bank()},
                      {"media.png", QByteArray("PNG")},
                      {"styles.css", QByteArray(".probe { color: red; }")}});

    DictionaryStore store(std::filesystem::path(root.path().toStdString()) / "installed");
    const auto imported = store.import_zip(zip);
    QVERIFY2(imported.ok, imported.error.c_str());

    DictionaryQueryService service("en", {imported.directory});
    QCOMPARE(service.media_file("Probe", "media.png"), std::string("PNG"));
    QVERIFY(service.media_file("Probe", "missing.png").empty());
    QVERIFY(service.media_file("Other", "media.png").empty());

    const auto styles = service.dictionary_styles();
    QCOMPARE(styles.size(), 1u);
    QCOMPARE(styles.front().first, std::string("Probe"));
    QVERIFY(styles.front().second.find(".probe { color: red; }") != std::string::npos);
}

void DictionaryTest::resolves_popup_media_by_dictionary_and_decoded_path() {
    using niratan::dictionary::DictionaryMediaService;
    using niratan::dictionary::MediaStatus;

    QTemporaryDir root;
    QVERIFY(root.isValid());
    const auto directory = std::filesystem::path(root.path().toStdString());
    const auto zip = directory / "dict.zip";
    const QByteArray audio("WAV\0bytes", 9);
    write_stored_zip(zip,
                     {{"index.json", minimal_index("Probe + 名")},
                      {"term_bank_1.json", minimal_term_bank()},
                      {"assets/picture.png", QByteArray("PNG")},
                      {"assets/voice %20.WAV", audio}});
    const auto installed = directory / "installed";
    DictionaryMediaService media(installed);
    const QUrl image("dict://?dictionary=Probe%20%2B%20%E5%90%8D&path=assets%2Fpicture.png");
    QCOMPARE(media.get(image).status, MediaStatus::Missing);
    const auto imported = DictionaryStore(installed).import_zip(zip);
    QVERIFY2(imported.ok, imported.error.c_str());

    const auto image_response = media.get(image);
    QCOMPARE(image_response.status, MediaStatus::Found);
    QCOMPARE(image_response.mime_type, QByteArray("image/png"));
    QCOMPARE(image_response.bytes, QByteArray("PNG"));
    const auto audio_response = media.get(
        QUrl("dict://?dictionary=Probe%20%2B%20%E5%90%8D&path=assets%2Fvoice%20%2520.WAV"));
    QCOMPARE(audio_response.status, MediaStatus::Found);
    QCOMPARE(audio_response.mime_type, QByteArray("audio/wav"));
    QCOMPARE(audio_response.bytes, audio);
    QCOMPARE(media.get(QUrl("dict://?dictionary=Other&path=assets/picture.png")).status,
             MediaStatus::Missing);
    QCOMPARE(media.get(QUrl("dict://?dictionary=Probe&path=../../etc/passwd")).status,
             MediaStatus::Missing);
    QCOMPARE(media.get(QUrl("dict://?dictionary=Probe")).status, MediaStatus::Invalid);
}

// Publishing and removing both bump the catalog generation.
void DictionaryTest::publishing_bumps_the_content_generation() {
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const auto installed = path_in(root, "installed");
    const auto zip = path_in(root, "dict.zip");
    write_stored_zip(
        zip, {{"index.json", minimal_index("Probe")}, {"term_bank_1.json", minimal_term_bank()}});
    QVERIFY(DictionaryStore(installed).import_zip(zip).ok);
    const auto generation_before = niratan::dictionary::dictionary_content_generation();

    QByteArray revised = minimal_term_bank();
    revised.replace("to make up one's mind", "to decide");
    QVERIFY(revised.contains("to decide"));
    write_stored_zip(zip, {{"index.json", minimal_index("Probe")}, {"term_bank_1.json", revised}});
    QVERIFY(DictionaryStore(installed).import_zip(zip).ok);
    const auto generation_after = niratan::dictionary::dictionary_content_generation();
    QVERIFY(generation_after > generation_before);

    QVERIFY(DictionaryStore(installed).remove(DictionaryType::term, "Probe"));
    QVERIFY(niratan::dictionary::dictionary_content_generation() > generation_after);
}

// A same-title update rebuilds the media query, so the popup serves the new
// revision's files.
void DictionaryTest::a_same_title_update_rebuilds_the_media_query() {
    using niratan::dictionary::MediaStatus;

    QTemporaryDir root;
    QVERIFY(root.isValid());
    const auto directory = std::filesystem::path(root.path().toStdString());
    const auto zip = directory / "dict.zip";
    write_stored_zip(zip,
                     {{"index.json", minimal_index("Probe + 名")},
                      {"term_bank_1.json", minimal_term_bank()},
                      {"assets/picture.png", QByteArray("PNG-ONE")}});
    const auto installed = directory / "installed";
    DictionaryMediaService media(installed);
    const QUrl image("dict://?dictionary=Probe%20%2B%20%E5%90%8D&path=assets%2Fpicture.png");
    const auto imported = DictionaryStore(installed).import_zip(zip);
    QVERIFY2(imported.ok, imported.error.c_str());
    QCOMPARE(media.get(image).status, MediaStatus::Found);
    QCOMPARE(media.get(image).bytes, QByteArray("PNG-ONE"));

    write_stored_zip(zip,
                     {{"index.json", minimal_index("Probe + 名")},
                      {"term_bank_1.json", minimal_term_bank()},
                      {"assets/picture.png", QByteArray("PNG-TWO")}});
    const auto updated = DictionaryStore(installed).import_zip(zip);
    QVERIFY2(updated.ok, updated.error.c_str());
    QCOMPARE(media.get(image).bytes, QByteArray("PNG-TWO"));
}

// A type scan creates the type directory and deletes visible entries whose
// index.json does not decode.
void DictionaryTest::a_type_scan_creates_and_cleans_its_directory() {
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const auto base = path_in(root, "installed");
    DictionaryStore store(base);

    QVERIFY(store.installed(DictionaryType::pitch).empty());
    QVERIFY(std::filesystem::is_directory(base / "Pitch"));

    const auto term = base / "Term";
    const auto good = term / "Good";
    QVERIFY(write_index(good, QStringLiteral("Index Title")));
    const auto bad = term / "Bad";
    QVERIFY(std::filesystem::create_directories(bad));
    QVERIFY(write_bytes(bad / "index.json", "{"));
    const auto empty = term / "Empty";
    QVERIFY(std::filesystem::create_directories(empty));
    const auto note = term / "note.txt";
    QVERIFY(write_bytes(note, "note"));
    const auto hidden = term / ".Hidden";
    QVERIFY(write_index(hidden, QStringLiteral("Hidden")));

    const std::vector<DictionaryInfo> found = store.installed(DictionaryType::term);
    QCOMPARE(found.size(), std::size_t(1));
    QCOMPARE(found.front().title, std::string("Good"));
    QVERIFY(found.front().path == good);
    QVERIFY(!std::filesystem::exists(bad));
    QVERIFY(!std::filesystem::exists(empty));
    QVERIFY(!std::filesystem::exists(note));
    QVERIFY(std::filesystem::is_directory(hidden));
}

// An import is published once per type whose importer count is above zero.
void DictionaryTest::import_writes_each_type_directory() {
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const auto base = path_in(root, "installed");
    const auto zip = path_in(root, "dict.zip");
    write_stored_zip(
        zip,
        {{"index.json", minimal_index(QStringLiteral("Probe"))},
         {"term_bank_1.json", minimal_term_bank()},
         {"term_meta_bank_1.json", QByteArrayLiteral(R"([["decide","freq",12345]])")}});

    DictionaryStore store(base);
    const auto imported = store.import_zip(zip);
    QVERIFY2(imported.ok, imported.error.c_str());
    QCOMPARE(imported.term_count, 1);
    QCOMPARE(imported.freq_count, 1);
    QCOMPARE(imported.pitch_count, 0);
    QCOMPARE(imported.kanji_count, 0);
    const std::vector<std::filesystem::path> expected = {base / "Term" / "Probe",
                                                         base / "Frequency" / "Probe"};
    QVERIFY(imported.directories == expected);
    QVERIFY(imported.directory == expected.front());
    QVERIFY(std::filesystem::exists(expected.at(0) / "index.json"));
    QVERIFY(std::filesystem::exists(expected.at(1) / "index.json"));

    QVERIFY(write_bytes(expected.at(0) / "stale.marker", "stale"));
    QVERIFY(write_bytes(expected.at(1) / "stale.marker", "stale"));

    const auto again = store.import_zip(zip);
    QVERIFY2(again.ok, again.error.c_str());
    QVERIFY(again.directories == expected);
    QVERIFY(!std::filesystem::exists(expected.at(0) / "stale.marker"));
    QVERIFY(!std::filesystem::exists(expected.at(1) / "stale.marker"));
    QVERIFY(std::filesystem::exists(expected.at(0) / "blobs.bin"));
    QVERIFY(std::filesystem::exists(expected.at(1) / "blobs.bin"));

    const auto term_only = path_in(root, "term_only.zip");
    write_stored_zip(term_only,
                     {{"index.json", minimal_index(QStringLiteral("OnlyTerm"))},
                      {"term_bank_1.json", minimal_term_bank()}});
    const auto only = store.import_zip(term_only);
    QVERIFY2(only.ok, only.error.c_str());
    QCOMPARE(only.directories.size(), std::size_t(1));
    QVERIFY(only.directory == base / "Term" / "OnlyTerm");
}

// The media scan covers every type directory, in Term, Frequency, Pitch,
// Kanji order, so dict:// resolves after the import went to a type directory.
void DictionaryTest::installed_scan_covers_every_type_for_media() {
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const auto base = path_in(root, "installed");
    const auto zip = path_in(root, "dict.zip");
    write_stored_zip(zip,
                     {{"index.json", minimal_index(QStringLiteral("Probe"))},
                      {"term_bank_1.json", minimal_term_bank()},
                      {"term_meta_bank_1.json", QByteArrayLiteral(R"([["decide","freq",12345]])")},
                      {"media.png", QByteArray("PNG")},
                      {"styles.css", QByteArray(".probe { color: red; }")}});

    DictionaryStore store(base);
    const auto imported = store.import_zip(zip);
    QVERIFY2(imported.ok, imported.error.c_str());

    const std::vector<std::filesystem::path> expected = {base / "Term" / "Probe",
                                                         base / "Frequency" / "Probe"};
    QVERIFY(store.installed() == expected);

    DictionaryMediaService media(base);
    const auto image = media.get(QUrl("dict://?dictionary=Probe&path=media.png"));
    QCOMPARE(image.status, MediaStatus::Found);
    QCOMPARE(image.mime_type, QByteArray("image/png"));
    QCOMPARE(image.bytes, QByteArray("PNG"));
}

// Each type is registered with its own hoshidicts call under the
// profile's language, so frequency and pitch dictionaries contribute.
void DictionaryTest::query_registers_each_dictionary_type() {
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const auto base = path_in(root, "installed");
    const auto zip = path_in(root, "dict.zip");
    write_stored_zip(
        zip,
        {{"index.json", minimal_index(QStringLiteral("Probe"))},
         {"term_bank_1.json", minimal_term_bank()},
         {"term_meta_bank_1.json",
          QByteArrayLiteral(
              R"([["decide","freq",12345],["decide","pitch",{"reading":"","pitches":[{"position":1}]}]])")}});

    DictionaryStore store(base);
    const auto imported = store.import_zip(zip);
    QVERIFY2(imported.ok, imported.error.c_str());

    LookupConfiguration configuration;
    configuration.term_dictionaries = {base / "Term" / "Probe"};
    configuration.frequency_dictionaries = {base / "Frequency" / "Probe"};
    configuration.pitch_dictionaries = {base / "Pitch" / "Probe"};
    configuration.language_id = "en";

    const auto found = DictionaryQueryService(configuration).lookup("decide", 8, 16);
    QVERIFY2(found.ok, found.error.c_str());
    QCOMPARE(found.entries.size(), std::size_t(1));
    const auto& entry = found.entries.front();
    QCOMPARE(entry.expression, std::string("decide"));
    QCOMPARE(entry.frequencies.size(), std::size_t(1));
    QCOMPARE(entry.frequencies.front().dictionary, std::string("Probe"));
    QCOMPARE(entry.frequencies.front().values.size(), std::size_t(1));
    QCOMPARE(entry.frequencies.front().values.front().value, 12345);
    QCOMPARE(entry.frequencies.front().values.front().display_value, std::string("12345"));
    QCOMPARE(entry.pitches.size(), std::size_t(1));
    QCOMPARE(entry.pitches.front().dictionary, std::string("Probe"));
    QCOMPARE(entry.pitches.front().positions, (std::vector<int>{1}));
    QVERIFY(entry.pitches.front().transcriptions.empty());

    LookupConfiguration term_only;
    term_only.term_dictionaries = {base / "Term" / "Probe"};
    term_only.language_id = "en";
    const auto without_metadata = DictionaryQueryService(term_only).lookup("decide", 8, 16);
    QVERIFY2(without_metadata.ok, without_metadata.error.c_str());
    QCOMPARE(without_metadata.entries.size(), std::size_t(1));
    QVERIFY(without_metadata.entries.front().frequencies.empty());
    QVERIFY(without_metadata.entries.front().pitches.empty());

    LookupConfiguration english;
    english.term_dictionaries = {base / "Term" / "Probe"};
    english.language_id = "en";
    const auto deinflected = DictionaryQueryService(english).lookup("decided", 8, 16);
    QVERIFY2(deinflected.ok, deinflected.error.c_str());
    QCOMPARE(deinflected.entries.size(), std::size_t(1));
    const auto& past_entry = deinflected.entries.front();
    QCOMPARE(past_entry.expression, std::string("decide"));
    bool has_past_step = false;
    for (const auto& trace : past_entry.traces) {
        for (const auto& step : trace) {
            if (step.name == "past" && step.description == "Simple past tense of a verb") {
                has_past_step = true;
            }
        }
    }
    QVERIFY(has_past_step);
}

// An empty configuration is not an error and returns no entries.
void DictionaryTest::an_empty_configuration_returns_no_entries() {
    LookupConfiguration configuration;
    configuration.language_id = "ja";

    const auto found = DictionaryQueryService(configuration).lookup("decide", 16, 16);
    QVERIFY2(found.ok, found.error.c_str());
    QVERIFY(found.entries.empty());
}

// Equal matched text and trace keys leave only the frequency value, with
// Descending preferring the larger value and Ascending the smaller one.
void DictionaryTest::frequency_order_reranks_equal_traces() {
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const auto base = path_in(root, "installed");
    const auto zip = path_in(root, "dict.zip");
    write_stored_zip(
        zip,
        {{"index.json", minimal_index(QStringLiteral("Probe"))},
         {"term_bank_1.json",
          QByteArrayLiteral(
              R"([["田","た","","",0,["field"],1,""],["他","た","","",0,["other"],1,""]])")},
         {"term_meta_bank_1.json", QByteArrayLiteral(R"([["田","freq",100],["他","freq",5]])")}});

    DictionaryStore store(base);
    const auto imported = store.import_zip(zip);
    QVERIFY2(imported.ok, imported.error.c_str());

    LookupConfiguration configuration;
    configuration.term_dictionaries = {base / "Term" / "Probe"};
    configuration.frequency_dictionaries = {base / "Frequency" / "Probe"};
    configuration.language_id = "ja";
    configuration.frequency_sort_dictionary = "Probe";

    configuration.frequency_sort_order = FrequencySortOrder::descending;
    const auto descending = DictionaryQueryService(configuration).lookup("た", 16, 16);
    QVERIFY2(descending.ok, descending.error.c_str());
    QVERIFY(descending.entries.size() >= 2);
    QCOMPARE(descending.entries.front().expression, std::string("田"));

    configuration.frequency_sort_order = FrequencySortOrder::ascending;
    const auto ascending = DictionaryQueryService(configuration).lookup("た", 16, 16);
    QVERIFY2(ascending.ok, ascending.error.c_str());
    QVERIFY(ascending.entries.size() >= 2);
    QCOMPARE(ascending.entries.front().expression, std::string("他"));
}

// The Japanese lookups below follow hoshidicts upstream (Manhhao/hoshidicts
// 34074bd): src/text_processor/text_processor.cpp for the preprocessors and
// src/deinflector.cpp for the rules, both now under src/language/ja/.
// Regression cases: emphatic sequences (aaf75c9, ad0be91), middle dots
// (30ad52f, 3f0c2d9), historical kana (e2a007f), -やしない (8e89a5d)
// and katakana boundaries (ad0be91).
namespace {

const niratan::dictionary::LookupEntry*
find_entry(const niratan::dictionary::LookupOutcome& outcome, const std::string& expression) {
    for (const auto& entry : outcome.entries) {
        if (entry.expression == expression) {
            return &entry;
        }
    }
    return nullptr;
}

bool has_trace_step(const niratan::dictionary::LookupEntry& entry, const std::string& name) {
    for (const auto& trace : entry.traces) {
        for (const auto& step : trace) {
            if (step.name == name) {
                return true;
            }
        }
    }
    return false;
}

niratan::dictionary::LookupOutcome
japanese_lookup(const QTemporaryDir& root, const QByteArray& term_bank, const std::string& text) {
    const auto zip = path_in(root, "dict.zip");
    write_stored_zip(
        zip,
        {{"index.json", minimal_index(QStringLiteral("Probe"))}, {"term_bank_1.json", term_bank}});
    DictionaryStore store(path_in(root, "installed"));
    const auto imported = store.import_zip(zip);
    if (!imported.ok) {
        niratan::dictionary::LookupOutcome failed;
        failed.error = "import failed: " + imported.error;
        return failed;
    }
    return DictionaryQueryService("ja", {imported.directory}).lookup(text, 16, 16);
}

}  // namespace

// An emphatic っ inside a word is collapsed, so すっごい finds すごい.
void DictionaryTest::emphatic_sokuon_collapses_to_the_plain_word() {
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const auto found = japanese_lookup(
        root, QByteArrayLiteral(R"([["すごい","すごい","","adj-i",0,["amazing"],1,""]])"),
        "すっごい");
    QVERIFY2(found.ok, found.error.c_str());
    const auto* entry = find_entry(found, "すごい");
    QVERIFY2(entry != nullptr, "すっごい did not find すごい");
    QCOMPARE(entry->matched, std::string("すっごい"));
}

// A katakana middle dot between two characters is dropped, so a name written
// with one finds the entry without.
void DictionaryTest::middle_dot_between_katakana_is_ignored() {
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const auto found = japanese_lookup(
        root,
        QByteArrayLiteral(
            R"([["カルミナブラーナ","カルミナブラーナ","","",0,["Carmina Burana"],1,""]])"),
        "カルミナ・ブラーナ");
    QVERIFY2(found.ok, found.error.c_str());
    const auto* entry = find_entry(found, "カルミナブラーナ");
    QVERIFY2(entry != nullptr, "カルミナ・ブラーナ did not find カルミナブラーナ");
    QCOMPARE(entry->matched, std::string("カルミナ・ブラーナ"));
}

// The historical kana terminal form 思ふ deinflects to the godan verb 思う.
void DictionaryTest::historical_kana_deinflects_to_the_modern_verb() {
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const auto found = japanese_lookup(
        root, QByteArrayLiteral(R"([["思う","おもう","","v5",0,["to think"],1,""]])"), "思ふ");
    QVERIFY2(found.ok, found.error.c_str());
    const auto* entry = find_entry(found, "思う");
    QVERIFY2(entry != nullptr, "思ふ did not find 思う");
    QCOMPARE(entry->matched, std::string("思ふ"));
    QVERIFY(has_trace_step(*entry, "-ふ"));
}

void DictionaryTest::yashinai_deinflects_to_the_verb() {
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const auto found =
        japanese_lookup(root, QByteArrayLiteral(R"([["書く","かく","","v5",0,["to write"],1,""]])"),
                        "書きやしない");
    QVERIFY2(found.ok, found.error.c_str());
    const auto* entry = find_entry(found, "書く");
    QVERIFY2(entry != nullptr, "書きやしない did not find 書く");
    QCOMPARE(entry->matched, std::string("書きやしない"));
    QVERIFY(has_trace_step(*entry, "-やしない"));
}

// A match may not end inside a katakana word that follows kana, except for an
// entry written in katakana.
void DictionaryTest::katakana_word_is_not_split_by_kana_conversion() {
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const auto found = japanese_lookup(
        root,
        QByteArrayLiteral(
            R"([["あのかき","あのかき","","",0,["hira"],1,""],["あのカキ","あのかき","","",0,["kata"],2,""]])"),
        "あのカキフライ");
    QVERIFY2(found.ok, found.error.c_str());
    const auto* katakana = find_entry(found, "あのカキ");
    QVERIFY2(katakana != nullptr, "あのカキフライ did not find あのカキ");
    QCOMPARE(katakana->matched, std::string("あのカキ"));
    QVERIFY2(find_entry(found, "あのかき") == nullptr,
             "a match ended inside the katakana word カキフライ");
}

// A pitch position given as a pattern string ("HL") is not a position: the
// dictionary still imports and looks up, only integer positions reach the
// entry, and a dictionary with only pattern strings adds no pitches.
void DictionaryTest::pitch_pattern_strings_are_not_positions() {
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const auto base = path_in(root, "installed");
    const auto zip = path_in(root, "dict.zip");
    write_stored_zip(
        zip,
        {{"index.json", minimal_index(QStringLiteral("Probe"))},
         {"term_bank_1.json", minimal_term_bank()},
         {"term_meta_bank_1.json",
          QByteArrayLiteral(
              R"([["decide","pitch",{"reading":"","pitches":[{"position":"HL"}]}],["decide","pitch",{"reading":"","pitches":[{"position":2}]}]])")}});

    DictionaryStore store(base);
    const auto imported = store.import_zip(zip);
    QVERIFY2(imported.ok, imported.error.c_str());

    LookupConfiguration configuration;
    configuration.term_dictionaries = {base / "Term" / "Probe"};
    configuration.pitch_dictionaries = {base / "Pitch" / "Probe"};
    configuration.language_id = "en";

    const auto found = DictionaryQueryService(configuration).lookup("decide", 8, 16);
    QVERIFY2(found.ok, found.error.c_str());
    QCOMPARE(found.entries.size(), std::size_t(1));
    const auto& entry = found.entries.front();
    QCOMPARE(entry.pitches.size(), std::size_t(1));
    QCOMPARE(entry.pitches.front().positions, (std::vector<int>{2}));

    const auto pattern_zip = path_in(root, "pattern.zip");
    write_stored_zip(
        pattern_zip,
        {{"index.json", minimal_index(QStringLiteral("Pattern"))},
         {"term_bank_1.json", minimal_term_bank()},
         {"term_meta_bank_1.json",
          QByteArrayLiteral(
              R"([["decide","pitch",{"reading":"","pitches":[{"position":"HL"}]}]])")}});
    const auto pattern_imported = store.import_zip(pattern_zip);
    QVERIFY2(pattern_imported.ok, pattern_imported.error.c_str());

    LookupConfiguration pattern_only;
    pattern_only.term_dictionaries = {base / "Term" / "Pattern"};
    pattern_only.pitch_dictionaries = {base / "Pitch" / "Pattern"};
    pattern_only.language_id = "en";

    const auto pattern_found = DictionaryQueryService(pattern_only).lookup("decide", 8, 16);
    QVERIFY2(pattern_found.ok, pattern_found.error.c_str());
    QCOMPARE(pattern_found.entries.size(), std::size_t(1));
    QVERIFY(pattern_found.entries.front().pitches.empty());
}

// Each transcription keeps its tags, so one IPA string listed for two dialects
// stays two transcriptions. A record written before tags were stored (blob
// type 3, the transcriptions without tag lists) still reads, without tags.
void DictionaryTest::ipa_transcriptions_keep_their_tags() {
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const auto base = path_in(root, "installed");
    const auto zip = path_in(root, "ipa.zip");
    write_stored_zip(
        zip,
        {{"index.json", minimal_index(QStringLiteral("IPA"))},
         {"term_bank_1.json", minimal_term_bank()},
         {"term_meta_bank_1.json",
          QByteArrayLiteral(
              R"([["decide","ipa",{"reading":"decide","transcriptions":[{"ipa":"/dɪˈsaɪd/","tags":["🇺🇸"]},{"ipa":"/dɪˈsaɪd/","tags":["🇬🇧","old"]},{"ipa":"/x/"}]}]])")},
         {"tag_bank_1.json",
          QByteArrayLiteral(
              R"([["🇺🇸","dialect",0,"United States",0],["🇬🇧","dialect",0,"England",0]])")}});

    DictionaryStore store(base);
    const auto imported = store.import_zip(zip);
    QVERIFY2(imported.ok, imported.error.c_str());

    LookupConfiguration configuration;
    configuration.term_dictionaries = {base / "Term" / "IPA"};
    configuration.pitch_dictionaries = {base / "Pitch" / "IPA"};
    configuration.language_id = "en";

    using Transcriptions = std::vector<niratan::dictionary::Transcription>;
    const auto transcriptions = [&]() -> Transcriptions {
        const auto found = DictionaryQueryService(configuration).lookup("decide", 8, 16);
        if (!found.ok || found.entries.size() != 1 || found.entries.front().pitches.size() != 1) {
            return {};
        }
        return found.entries.front().pitches.front().transcriptions;
    };
    QCOMPARE(transcriptions(),
             (Transcriptions{{"/dɪˈsaɪd/", {"🇺🇸"}}, {"/dɪˈsaɪd/", {"🇬🇧", "old"}}, {"/x/", {}}}));

    // Rewrite the record as the earlier importer wrote it: the type byte
    // before "decide" and "ipa" becomes 3, and the reader then stops after
    // each IPA string, as the earlier layout had nothing after it.
    const auto blobs_path = base / "Pitch" / "IPA" / "blobs.bin";
    QFile blobs(QString::fromStdString(blobs_path.string()));
    QVERIFY(blobs.open(QIODevice::ReadWrite));
    QByteArray bytes = blobs.readAll();
    const QByteArray record = QByteArray("\x04\x06\x00", 3) + "decide" + "\x03" + "ipa";
    const qsizetype at = bytes.indexOf(record);
    QVERIFY(at >= 0);
    // A single transcription in the earlier layout ends the record after its
    // IPA string; later transcriptions would be misread, so the rewritten
    // record lists only the first.
    const qsizetype count = at + record.size() + 2 + QByteArray("decide").size();
    QCOMPARE(bytes.at(count), char(3));
    bytes[at] = char(3);
    bytes[count] = char(1);
    QVERIFY(blobs.seek(0));
    QCOMPARE(blobs.write(bytes), bytes.size());
    blobs.close();

    QCOMPARE(transcriptions(), (Transcriptions{{"/dɪˈsaɪd/", {}}}));
}

QTEST_APPLESS_MAIN(DictionaryTest)
#include "tst_dictionary.moc"
