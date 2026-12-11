// SPDX-License-Identifier: GPL-3.0-or-later
//
// The dictionary page's search history through DictionaryPopupModel. Follows
// Hoshi Reader d7bdfdc Features/Dictionary/DictionarySearchView.swift
// (runLookup, addToSearchHistory, the overlay's lastQuery condition,
// SearchHistoryView.sections and dayFormatter, onClear) and 185bcf5
// (onDelete). An installed Probe dictionary answers "decide" and "school".

#include "data_root.h"
#include "services/dictionary/dictionary_store.h"
#include "services/dictionary/search_history.h"
#include "services/storage/app_paths.h"
#include "viewmodels/dictionary/dictionary_popup_model.h"
#include "yomitan_fixture.h"

#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QSignalSpy>
#include <QTest>
#include <QVariantMap>

#include <filesystem>
#include <memory>

using niratan::dictionary::DictionaryStore;
using niratan::dictionary::search_history_path;
using niratan::test::TempDataRoot;
using niratan::viewmodels::DictionaryPopupModel;

namespace {

// Seconds between 1970-01-01 and Swift's reference date 2001-01-01, both UTC.
constexpr double reference_offset = 978307200;

std::filesystem::path history_file() {
    return search_history_path(niratan::storage::data_root());
}

QJsonArray stored() {
    QFile file(QString::fromStdString(history_file().string()));
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).array()
                                          : QJsonArray{};
}

QStringList stored_terms() {
    QStringList terms;
    for (const QJsonValue& value : stored()) {
        terms.append(value.toObject().value("term").toString());
    }
    return terms;
}

bool write_history(const QJsonArray& entries) {
    QFile file(QString::fromStdString(history_file().string()));
    const QByteArray bytes = QJsonDocument(entries).toJson();
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
        file.write(bytes) == bytes.size();
}

// Local noon `days_ago` days before today, in reference-date seconds.
double local_noon(int days_ago) {
    const QDateTime noon(QDate::currentDate().addDays(-days_ago), QTime(12, 0));
    return double(noon.toSecsSinceEpoch()) - reference_offset;
}

QJsonObject entry(const QString& term, double date) {
    return {{"term", term}, {"date", date}};
}

QVariantMap section(const QString& day, const QStringList& terms) {
    return {{"day", day}, {"terms", terms}};
}

QList<QVariantMap> sections(const DictionaryPopupModel& model) {
    QList<QVariantMap> result;
    for (const QVariant& value : model.search_history()) {
        QVariantMap map = value.toMap();
        map.insert("terms", map.value("terms").toStringList());
        result.append(map);
    }
    return result;
}

}  // namespace

class DictionarySearchHistoryTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void init();
    void a_page_search_with_entries_is_added_first();
    void only_a_page_search_with_entries_adds();
    void remove_and_clear_update_the_file_and_sections();
    void sections_group_consecutive_entries_by_local_day();
    void last_query_is_the_trimmed_query_of_the_last_lookup();

   private:
    std::unique_ptr<TempDataRoot> root_;
};

void DictionarySearchHistoryTest::initTestCase() {
    root_ = std::make_unique<TempDataRoot>();
    QVERIFY(root_->isValid());
    const auto zip = std::filesystem::path(root_->path().toStdString()) / "dictionary.zip";
    niratan::test::write_stored_zip(
        zip,
        {{"index.json", niratan::test::minimal_index("Probe")},
         {"term_bank_1.json",
          QByteArray(R"([["decide","","","v",0,["to make up one's mind"],1,""],)"
                     R"(["school","","","",0,["a place to learn"],2,""]])")}});
    const auto dictionaries = niratan::storage::dictionaries_root();
    QVERIFY(!dictionaries.empty());
    const auto imported = DictionaryStore(dictionaries).import_zip(zip);
    QVERIFY2(imported.ok, imported.error.c_str());
}

void DictionarySearchHistoryTest::init() {
    std::error_code ignored;
    std::filesystem::remove(history_file(), ignored);
}

// B2, B9: runLookup trims, and a lookup with results runs addToSearchHistory
// with .now; the sections follow at once.
void DictionarySearchHistoryTest::a_page_search_with_entries_is_added_first() {
    DictionaryPopupModel model;
    model.setPage(true);
    QSignalSpy changed(&model, &DictionaryPopupModel::searchHistoryChanged);
    QCOMPARE(model.search_history(), QVariantList{});

    const double before = double(QDateTime::currentMSecsSinceEpoch()) / 1000 - reference_offset;
    model.lookup(QStringLiteral("  decide \n"));
    const double after = double(QDateTime::currentMSecsSinceEpoch()) / 1000 - reference_offset;
    QVERIFY(model.has_results());
    QCOMPARE(changed.size(), 1);
    const QJsonArray first = stored();
    QCOMPARE(first.size(), 1);
    QCOMPARE(first.at(0).toObject().value("term").toString(), QStringLiteral("decide"));
    const double date = first.at(0).toObject().value("date").toDouble();
    QVERIFY2(date >= before - 0.001 && date <= after + 0.001, qPrintable(QString::number(date)));
    QCOMPARE(sections(model), (QList<QVariantMap>{section("Today", {"decide"})}));

    model.lookup(QStringLiteral("school"));
    model.lookup(QStringLiteral("decide"));
    QCOMPARE(stored_terms(), (QStringList{"decide", "school"}));
    QVERIFY(stored().at(0).toObject().value("date").toDouble() >= date);
    QCOMPARE(sections(model), (QList<QVariantMap>{section("Today", {"decide", "school"})}));
    QCOMPARE(changed.size(), 3);

    // A page model created later reads the same file.
    DictionaryPopupModel reopened;
    reopened.setPage(true);
    QCOMPARE(sections(reopened), (QList<QVariantMap>{section("Today", {"decide", "school"})}));
}

// B3: runLookup is the only caller of addToSearchHistory.
void DictionarySearchHistoryTest::only_a_page_search_with_entries_adds() {
    DictionaryPopupModel popup;
    popup.lookup(QStringLiteral("decide"));
    QVERIFY(popup.has_results());
    QVERIFY(!std::filesystem::exists(history_file()));
    QCOMPARE(popup.search_history(), QVariantList{});

    DictionaryPopupModel model;
    model.setPage(true);
    QSignalSpy changed(&model, &DictionaryPopupModel::searchHistoryChanged);
    model.lookup(QString());
    model.lookup(QStringLiteral(" \n "));
    model.lookup(QStringLiteral("zzzz"));
    QVERIFY(!model.has_results());
    QVERIFY(!std::filesystem::exists(history_file()));

    model.lookup(QStringLiteral("decide"));
    QCOMPARE(stored_terms(), QStringList{"decide"});
    QCOMPARE(model.lookupRedirect(QStringLiteral("school")), 1);
    QCOMPARE(model.lookupSelection(QStringLiteral("school"), QVariant()), 1);
    QVERIFY(!model.queryTextSelected(QStringLiteral("school")).isEmpty());
    QCOMPARE(stored_terms(), QStringList{"decide"});
    QCOMPARE(changed.size(), 1);

    // The lookup card and the reader and video popups are hosts with page
    // off; their lookups never add, even while the page has a history.
    DictionaryPopupModel card;
    card.lookup(QStringLiteral("school"));
    QCOMPARE(stored_terms(), QStringList{"decide"});
}

// B4, B9: onDelete removes every equal term, onClear saves [].
void DictionarySearchHistoryTest::remove_and_clear_update_the_file_and_sections() {
    QVERIFY(write_history(QJsonArray{entry("school", local_noon(0)), entry("decide", local_noon(0)),
                                     entry("school", local_noon(0))}));
    DictionaryPopupModel model;
    model.setPage(true);
    QCOMPARE(sections(model),
             (QList<QVariantMap>{section("Today", {"school", "decide", "school"})}));
    QSignalSpy changed(&model, &DictionaryPopupModel::searchHistoryChanged);

    model.removeSearchTerm(QStringLiteral("school"));
    QCOMPARE(changed.size(), 1);
    QCOMPARE(stored_terms(), QStringList{"decide"});
    QCOMPARE(sections(model), (QList<QVariantMap>{section("Today", {"decide"})}));

    model.clearSearchHistory();
    QCOMPARE(changed.size(), 2);
    QFile file(QString::fromStdString(history_file().string()));
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    QVERIFY(document.isArray());
    QCOMPARE(document.array(), QJsonArray{});
    QCOMPARE(model.search_history(), QVariantList{});
}

// B7: SearchHistoryView.sections (Calendar.startOfDay, consecutive entries)
// and dayFormatter (relative: Today, Yesterday, else the date).
void DictionarySearchHistoryTest::sections_group_consecutive_entries_by_local_day() {
    QVERIFY(write_history(QJsonArray{entry("a", local_noon(0)), entry("b", local_noon(0) - 3600),
                                     entry("c", local_noon(1)), entry("d", local_noon(3)),
                                     entry("e", local_noon(3) - 60), entry("f", local_noon(0))}));
    DictionaryPopupModel model;
    model.setPage(true);
    const QString older = QLocale().toString(QDate::currentDate().addDays(-3), QLocale::LongFormat);
    QCOMPARE(sections(model),
             (QList<QVariantMap>{section("Today", {"a", "b"}), section("Yesterday", {"c"}),
                                 section(older, {"d", "e"}), section("Today", {"f"})}));

    DictionaryPopupModel off;
    QCOMPARE(off.search_history(), QVariantList{});
}

// B6: the overlay's condition reads lastQuery, the trimmed query.
void DictionarySearchHistoryTest::last_query_is_the_trimmed_query_of_the_last_lookup() {
    DictionaryPopupModel model;
    model.setPage(true);
    QCOMPARE(model.last_query(), QString());
    model.lookup(QStringLiteral(" decide "));
    QCOMPARE(model.last_query(), QStringLiteral("decide"));
    model.lookup(QStringLiteral("zzzz"));
    QCOMPARE(model.last_query(), QStringLiteral("zzzz"));
    model.lookup(QStringLiteral("   "));
    QCOMPARE(model.last_query(), QString());
    model.lookup(QStringLiteral("decide"));
    model.clear();
    QCOMPARE(model.last_query(), QString());
}

QTEST_GUILESS_MAIN(DictionarySearchHistoryTest)

#include "tst_dictionary_search_history.moc"
