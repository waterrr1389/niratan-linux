// SPDX-License-Identifier: GPL-3.0-or-later
//
// Follows Hoshi Reader d7bdfdc Features/Dictionary/DictionarySearchView.swift
// (SearchHistoryEntry, maxSearchHistory, addToSearchHistory,
// saveSearchHistory, loadSearchHistory, onClear), 185bcf5 (onDelete) and
// Core/BookStorage.swift (FileNames.searchHistory, save with .prettyPrinted
// and .atomic, load ?? []).

#include "services/dictionary/search_history.h"

#include <QByteArray>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

#include <filesystem>
#include <string>
#include <vector>

using niratan::dictionary::max_search_history;
using niratan::dictionary::search_history_path;
using niratan::dictionary::SearchHistory;
using niratan::dictionary::SearchHistoryEntry;

namespace {

QByteArray read_file(const std::filesystem::path& path) {
    QFile file(QString::fromStdString(path.string()));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

bool write_file(const std::filesystem::path& path, const QByteArray& bytes) {
    QFile file(QString::fromStdString(path.string()));
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
        file.write(bytes) == bytes.size();
}

QJsonArray stored(const std::filesystem::path& root) {
    return QJsonDocument::fromJson(read_file(search_history_path(root))).array();
}

QJsonObject entry(const QString& term, double date) {
    return {{"term", term}, {"date", date}};
}

}  // namespace

class SearchHistoryTest : public QObject {
    Q_OBJECT

   private slots:
    void the_file_is_an_indented_array_newest_first();
    void add_moves_an_existing_term_first_with_the_new_date();
    void the_history_keeps_the_newest_thousand();
    void remove_drops_every_entry_with_that_term();
    void clear_saves_an_empty_array();
    void a_stored_file_loads_in_order();
    void a_missing_or_undecodable_file_is_empty_and_kept_data();
    void a_missing_or_undecodable_file_is_empty_and_kept();
    void a_damaged_file_is_replaced_on_the_next_change();
};

// B1: FileNames.searchHistory inside the app directory; SearchHistoryEntry
// encoded by JSONEncoder (Date as reference-date seconds) and written
// .prettyPrinted.
void SearchHistoryTest::the_file_is_an_indented_array_newest_first() {
    QTemporaryDir data;
    QVERIFY(data.isValid());
    const std::filesystem::path root = data.path().toStdString();
    QCOMPARE(search_history_path(root), root / "search_history.json");
    SearchHistory history(root);
    QVERIFY(history.entries().empty());
    QVERIFY(!std::filesystem::exists(search_history_path(root)));

    history.add("決定", 800000000.25);
    history.add("school", 800000100.5);
    const QByteArray bytes = read_file(search_history_path(root));
    QVERIFY(bytes.contains('\n'));
    QCOMPARE(
        QJsonDocument::fromJson(bytes).array(),
        (QJsonArray{entry("school", 800000100.5), entry(QStringLiteral("決定"), 800000000.25)}));
    QCOMPARE(history.entries(),
             (std::vector<SearchHistoryEntry>{{"school", 800000100.5}, {"決定", 800000000.25}}));
}

// B2: addToSearchHistory removes equal terms, inserts first with .now.
void SearchHistoryTest::add_moves_an_existing_term_first_with_the_new_date() {
    QTemporaryDir data;
    QVERIFY(data.isValid());
    const std::filesystem::path root = data.path().toStdString();
    SearchHistory history(root);
    history.add("a", 1.0);
    history.add("b", 2.0);
    history.add("a", 3.5);
    QCOMPARE(history.entries(), (std::vector<SearchHistoryEntry>{{"a", 3.5}, {"b", 2.0}}));
    QCOMPARE(stored(root), (QJsonArray{entry("a", 3.5), entry("b", 2.0)}));
}

// B2: maxSearchHistory = 1000, searchHistory.prefix(maxSearchHistory).
void SearchHistoryTest::the_history_keeps_the_newest_thousand() {
    QTemporaryDir data;
    QVERIFY(data.isValid());
    const std::filesystem::path root = data.path().toStdString();
    QCOMPARE(max_search_history, std::size_t(1000));
    SearchHistory history(root);
    for (int index = 0; index <= 1000; ++index) {
        history.add("term" + std::to_string(index), index);
    }
    QCOMPARE(history.entries().size(), std::size_t(1000));
    QCOMPARE(history.entries().front(), (SearchHistoryEntry{"term1000", 1000}));
    QCOMPARE(history.entries().back(), (SearchHistoryEntry{"term1", 1}));
    QCOMPARE(stored(root).size(), 1000);
}

// B4: 185bcf5 onDelete, searchHistory.removeAll { $0.term == term }.
void SearchHistoryTest::remove_drops_every_entry_with_that_term() {
    QTemporaryDir data;
    QVERIFY(data.isValid());
    const std::filesystem::path root = data.path().toStdString();
    QVERIFY(write_file(
        search_history_path(root),
        QJsonDocument(QJsonArray{entry("a", 3), entry("b", 2), entry("a", 1)}).toJson()));
    SearchHistory history(root);
    QCOMPARE(history.entries().size(), std::size_t(3));
    history.remove("a");
    QCOMPARE(history.entries(), (std::vector<SearchHistoryEntry>{{"b", 2}}));
    QCOMPARE(stored(root), (QJsonArray{entry("b", 2)}));
    history.remove("missing");
    QCOMPARE(stored(root), (QJsonArray{entry("b", 2)}));
}

// B4: d7bdfdc onClear saves [].
void SearchHistoryTest::clear_saves_an_empty_array() {
    QTemporaryDir data;
    QVERIFY(data.isValid());
    const std::filesystem::path root = data.path().toStdString();
    SearchHistory history(root);
    history.add("a", 1);
    history.clear();
    QVERIFY(history.entries().empty());
    const QJsonDocument document = QJsonDocument::fromJson(read_file(search_history_path(root)));
    QVERIFY(document.isArray());
    QCOMPARE(document.array(), QJsonArray{});
}

// B1: loadSearchHistory; unknown members are ignored by Decodable.
void SearchHistoryTest::a_stored_file_loads_in_order() {
    QTemporaryDir data;
    QVERIFY(data.isValid());
    const std::filesystem::path root = data.path().toStdString();
    QJsonObject extra = entry("second", 5);
    extra.insert("other", true);
    QVERIFY(write_file(search_history_path(root),
                       QJsonDocument(QJsonArray{entry("first", 800000000.75), extra}).toJson()));
    SearchHistory history(root);
    QCOMPARE(history.entries(),
             (std::vector<SearchHistoryEntry>{{"first", 800000000.75}, {"second", 5}}));
}

// B1: BookStorage.load returns nil for a missing or undecodable file, and the
// view uses [] without writing.
void SearchHistoryTest::a_missing_or_undecodable_file_is_empty_and_kept_data() {
    QTest::addColumn<QByteArray>("bytes");
    QTest::newRow("missing") << QByteArray();
    QTest::newRow("not json") << QByteArray("[{\"term\":");
    QTest::newRow("object") << QByteArray(R"({"term":"a","date":1})");
    QTest::newRow("missing date") << QByteArray(R"([{"term":"a","date":1},{"term":"b"}])");
    QTest::newRow("string date") << QByteArray(R"([{"term":"a","date":"1"}])");
    QTest::newRow("number term") << QByteArray(R"([{"term":1,"date":1}])");
    QTest::newRow("null entry") << QByteArray(R"([null])");
}

void SearchHistoryTest::a_missing_or_undecodable_file_is_empty_and_kept() {
    QFETCH(QByteArray, bytes);
    QTemporaryDir data;
    QVERIFY(data.isValid());
    const std::filesystem::path root = data.path().toStdString();
    const auto path = search_history_path(root);
    if (!bytes.isEmpty()) {
        QVERIFY(write_file(path, bytes));
    }
    SearchHistory history(root);
    QVERIFY(history.entries().empty());
    QCOMPARE(std::filesystem::exists(path), !bytes.isEmpty());
    QCOMPARE(read_file(path), bytes);
}

// BookStorage.save writes .atomic over whatever is there.
void SearchHistoryTest::a_damaged_file_is_replaced_on_the_next_change() {
    QTemporaryDir data;
    QVERIFY(data.isValid());
    const std::filesystem::path root = data.path().toStdString();
    QVERIFY(write_file(search_history_path(root), "not json"));
    SearchHistory history(root);
    history.add("a", 1);
    QCOMPARE(stored(root), (QJsonArray{entry("a", 1)}));
}

QTEST_APPLESS_MAIN(SearchHistoryTest)

#include "tst_search_history.moc"
