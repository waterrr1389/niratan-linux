// SPDX-License-Identifier: GPL-3.0-or-later
#include "models/books/book.h"
#include "services/books/book_storage.h"
#include "services/storage/app_paths.h"
#include "viewmodels/library/library_view_model.h"

#include <QFile>
#include <QVariantList>
#include <QSignalSpy>
#include <QTest>

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "../flows/epub_fixture.h"
#include "data_root.h"

using niratan::books::BookInfo;
using niratan::books::Bookmark;
using niratan::books::BookMetadata;
using niratan::books::BookShelf;
using niratan::books::BookStorage;
using niratan::books::ChapterInfo;
using niratan::viewmodels::LibraryViewModel;

namespace {

void add_book(const BookStorage& storage, const std::string& folder, double progress) {
    BookMetadata book;
    book.id = "ID-" + folder;
    book.title = folder;
    book.folder = folder;
    book.character_count = 1000;
    QVERIFY(storage.save_metadata(book));
    Bookmark bookmark;
    bookmark.progress = progress;
    bookmark.character_count = static_cast<int>(progress * 1000);
    QVERIFY(storage.save_bookmark(folder, bookmark));
}

QStringList entries(const QVariantList& rows, const QString& key) {
    QStringList values;
    for (const QVariant& row : rows) {
        values.append(row.toMap().value(key).toString());
    }
    return values;
}

void add_titled_book(const BookStorage& storage, const std::string& folder,
                     const std::string& title, std::optional<std::string> renamed = {}) {
    BookMetadata book;
    book.id = "ID-" + folder;
    book.title = title;
    book.renamed_title = std::move(renamed);
    book.folder = folder;
    book.character_count = 1000;
    QVERIFY(storage.save_metadata(book));
}

// The books, in their current order, whose folder is in `folders`.
QVariantList books_in(const LibraryViewModel& model, const QStringList& folders) {
    QVariantList kept;
    for (const QVariant& book : model.books()) {
        if (folders.contains(book.toMap().value(QStringLiteral("folder")).toString())) {
            kept.append(book);
        }
    }
    return kept;
}

QVariantList displayed(const LibraryViewModel& model) {
    return model.property("displayedBooks").toList();
}

bool write_corrupt(const std::filesystem::path& path) {
    QFile file(QString::fromStdString(path.string()));
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
        file.write(QByteArray("not json")) == 8;
}

}  // namespace

class LibraryViewModelTest : public QObject {
    Q_OBJECT

   private slots:
    void smart_counts_drop_a_book_marked_read();
    void drop_skips_duplicates_and_reports_failures_by_name();
    void a_bad_file_among_good_ones_is_listed_when_the_import_ends();
    void export_commands_copy_and_report();
    void book_drag_persists_manual_order_data();
    void book_drag_persists_manual_order();
    void named_shelf_drag_persists_only_its_order();
    void shelf_drag_persists_order_without_changing_selection();
    void a_failed_book_order_write_is_reported();
    void a_failed_shelf_write_is_reported();
    void a_failed_library_prefs_write_is_reported();
    void a_book_names_its_title_and_cover_for_mined_cards();
    void a_failed_metadata_write_is_reported();
    void a_failed_load_normalization_is_reported();
    void displayed_books_match_the_display_or_stored_title();
};

// Marking a book read moves it out of Currently Reading without a refresh;
// the count still follows and booksChanged fires.
void LibraryViewModelTest::smart_counts_drop_a_book_marked_read() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const BookStorage storage(niratan::storage::data_root());
    add_book(storage, "reading", 0.4);
    BookInfo info;
    info.character_count = 1000;
    info.chapter_info["chapter"] = ChapterInfo{0, 0, 1000, std::nullopt};
    QVERIFY(storage.save_book_info("reading", info));

    LibraryViewModel model;
    QCOMPARE(model.property("smartCounts").toMap().value(QStringLiteral("reading")).toInt(), 1);

    QSignalSpy changed(&model, &LibraryViewModel::booksChanged);
    model.markRead(QStringLiteral("reading"));
    QVERIFY(changed.count() > 0);
    QCOMPARE(model.property("smartCounts").toMap().value(QStringLiteral("reading")).toInt(), 0);
    QCOMPARE(model.property("smartCounts").toMap().value(QStringLiteral("all")).toInt(), 1);
}

// Import skips an existing title and says so; a real failure is reported by file name
// after the other files were attempted.
void LibraryViewModelTest::drop_skips_duplicates_and_reports_failures_by_name() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const QString same = root.path() + QStringLiteral("/Same.epub");
    const QString good = root.path() + QStringLiteral("/Good.epub");
    QVERIFY(niratan::test::write_epub(same.toStdString(), "Same", "一", "二"));
    QVERIFY(niratan::test::write_epub(good.toStdString(), "Good", "三", "四"));
    const QString broken = root.path() + QStringLiteral("/broken.epub");
    QFile broken_file(broken);
    QVERIFY(broken_file.open(QIODevice::WriteOnly));
    broken_file.write("not an epub");
    broken_file.close();

    LibraryViewModel model;
    QSignalSpy skipped(&model, &LibraryViewModel::importSkipped);
    QVERIFY(model.importDroppedEPUBs({QUrl::fromLocalFile(same), QUrl::fromLocalFile(same)}));
    QTRY_VERIFY(model.import_progress().isEmpty());
    QTRY_COMPARE(skipped.count(), 1);
    QCOMPARE(skipped.at(0).at(0).toString(), QStringLiteral("Already in the library: Same.epub"));
    QCOMPARE(model.property("bookCount").toInt(), 1);
    QCOMPARE(model.error(), QString());

    QVERIFY(model.importDroppedEPUBs({QUrl::fromLocalFile(broken), QUrl::fromLocalFile(good)}));
    QTRY_VERIFY(model.import_progress().isEmpty());
    QCOMPARE(model.property("bookCount").toInt(), 2);
    QVERIFY(model.error().contains(QStringLiteral("broken.epub")));
    QVERIFY(model.isImportError());
    QCOMPARE(skipped.count(), 1);

    // A whole folder again names a few and counts the rest.
    model.importBooks(QList<QUrl>(5, QUrl::fromLocalFile(same)));
    QTRY_COMPARE(skipped.count(), 2);
    QCOMPARE(skipped.at(1).at(0).toString(),
             QStringLiteral("Already in the library: Same.epub, Same.epub, Same.epub and 2 more"));
}

// The import returns at once and shows where it is; the page that comes after
// the one it was started on lists the books and the file that failed.
void LibraryViewModelTest::a_bad_file_among_good_ones_is_listed_when_the_import_ends() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const QString first = root.path() + QStringLiteral("/First.epub");
    const QString broken = root.path() + QStringLiteral("/broken.epub");
    const QString last = root.path() + QStringLiteral("/Last.epub");
    QVERIFY(niratan::test::write_epub(first.toStdString(), "First", "一", "二"));
    QVERIFY(niratan::test::write_epub(last.toStdString(), "Last", "三", "四"));
    QVERIFY(write_corrupt(broken.toStdString()));
    // What an import cut off by a crash left behind is no book.
    const BookStorage storage(niratan::storage::data_root());
    add_book(storage, ".importing-left", 0.0);

    auto started_on = std::make_unique<LibraryViewModel>();
    QCOMPARE(started_on->book_count(), 0);
    started_on->importBooks(
        {QUrl::fromLocalFile(first), QUrl::fromLocalFile(broken), QUrl::fromLocalFile(last)});
    QVERIFY2(started_on->import_progress().contains(QLatin1Char('3')),
             "the import held the window until it was done");
    started_on.reset();

    LibraryViewModel model;
    QTRY_VERIFY(model.import_progress().isEmpty());
    QCOMPARE(model.book_count(), 2);
    QVERIFY(model.isImportError());
    QVERIFY(model.error().contains(QStringLiteral("broken.epub")));
    QVERIFY(!model.error().contains(QStringLiteral("First.epub")));
    QVERIFY(!storage.has_book_directory(".importing-left"));
}

// Export names the file from the display title, copies the EPUB and reports
// success; a refused destination reports an error and changes nothing.
void LibraryViewModelTest::export_commands_copy_and_report() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const BookStorage storage(niratan::storage::data_root());
    const QString source = root.path() + QStringLiteral("/Story.epub");
    QVERIFY(niratan::test::write_epub(source.toStdString(), "Story", "一", "二"));
    QVERIFY(storage.import_book(source.toStdString()).book.has_value());
    auto metadata = storage.load_metadata("Story");
    QVERIFY(metadata.has_value());
    metadata->renamed_title = "\u3000Renamed\u3000";
    QVERIFY(storage.save_metadata(*metadata));
    add_book(storage, "plain", 0.0);

    LibraryViewModel model;
    QVERIFY(model.canExportBook(QStringLiteral("Story")));
    QVERIFY(!model.canExportBook(QStringLiteral("plain")));
    QVERIFY(!model.canExportBook(QStringLiteral("missing")));
    QCOMPARE(model.exportBaseName(QStringLiteral("Story")), QStringLiteral("Renamed"));

    const QVariantList before = model.books();
    const QString destination = root.path() + QStringLiteral("/out.epub");
    QSignalSpy exported(&model, &LibraryViewModel::bookExported);
    model.exportBook(QStringLiteral("Story"), QUrl::fromLocalFile(destination));
    QCOMPARE(exported.count(), 1);
    QCOMPARE(exported.at(0).at(0).toString(), destination);
    QVERIFY(QFile::exists(destination));
    QCOMPARE(model.books(), before);
    QVERIFY(storage.load_shelves().empty());

    const QString invalid = root.path() + QStringLiteral("/missing/out.epub");
    QSignalSpy errors(&model, &LibraryViewModel::errorChanged);
    model.exportBook(QStringLiteral("Story"), QUrl::fromLocalFile(invalid));
    QCOMPARE(exported.count(), 1);
    QVERIFY(!model.error().isEmpty());
    QVERIFY(errors.count() > 0);
    QCOMPARE(model.books(), before);
}

void LibraryViewModelTest::book_drag_persists_manual_order_data() {
    QTest::addColumn<QString>("section");
    QTest::addColumn<int>("starting_sort");
    QTest::addColumn<QStringList>("displayed");
    QTest::addColumn<QStringList>("stored");
    QTest::newRow("all from title") << QStringLiteral("all") << 1 << QStringList{"a", "d", "c", "b"}
                                    << QStringList{"ID-a", "ID-d", "ID-c", "ID-b"};
    QTest::newRow("unshelved from recent")
        << QStringLiteral("unshelved") << 0 << QStringList{"a", "d"}
        << QStringList{"ID-c", "ID-b", "ID-a", "ID-d"};
}

void LibraryViewModelTest::book_drag_persists_manual_order() {
    QFETCH(QString, section);
    QFETCH(int, starting_sort);
    QFETCH(QStringList, displayed);
    QFETCH(QStringList, stored);
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const BookStorage storage(niratan::storage::data_root());
    add_book(storage, "a", 0.2);
    add_book(storage, "b", 0.2);
    add_book(storage, "c", 0.0);
    add_book(storage, "d", 0.0);
    const std::vector<BookShelf> shelves{{"Shelf", {"ID-b", "ID-c"}}};
    const std::vector<std::string> original{"ID-d", "ID-c", "ID-b", "ID-a"};
    QVERIFY(storage.save_shelves(shelves));
    QVERIFY(storage.save_book_order(original));

    LibraryViewModel model;
    model.setSortOption(starting_sort);
    QSignalSpy sorted(&model, &LibraryViewModel::sortChanged);
    model.setSelectedShelf(QStringLiteral("reading"));
    QVERIFY(!model.reorderBook(QStringLiteral("a"), QStringLiteral("b")));
    model.setSelectedShelf(QStringLiteral("unshelved"));
    QVERIFY(!model.reorderBook(QStringLiteral("a"), QStringLiteral("b")));
    QVERIFY(!model.reorderBook(QStringLiteral("b"), QStringLiteral("a")));
    QVERIFY(!model.reorderBook(QStringLiteral("a"), QStringLiteral("a")));
    QVERIFY(!model.reorderBook(QStringLiteral("a"), QStringLiteral("missing")));
    QCOMPARE(sorted.count(), 0);
    QCOMPARE(storage.load_library_prefs().sort_option, starting_sort);
    QCOMPARE(storage.load_book_order(), original);

    model.setSelectedShelf(section);
    // The title order would move a after d. Manual order puts a before d.
    QVERIFY(model.reorderBook(QStringLiteral("a"), QStringLiteral("d")));
    QCOMPARE(sorted.count(), 1);
    QCOMPARE(model.sort_option(), 2);
    QCOMPARE(storage.load_library_prefs().sort_option, 2);
    QCOMPARE(entries(model.books(), QStringLiteral("folder")), displayed);
    std::vector<std::string> expected;
    for (const QString& id : stored) {
        expected.push_back(id.toStdString());
    }
    QCOMPARE(storage.load_book_order(), expected);
    QCOMPARE(storage.load_shelves(), shelves);
}

void LibraryViewModelTest::named_shelf_drag_persists_only_its_order() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const BookStorage storage(niratan::storage::data_root());
    add_book(storage, "a", 0.0);
    add_book(storage, "b", 0.0);
    add_book(storage, "c", 0.0);
    const std::vector<std::string> global{"ID-c", "ID-b", "ID-a"};
    QVERIFY(storage.save_book_order(global));
    QVERIFY(storage.save_shelves(
        {BookShelf{"Shelf", {"ID-a", "ID-b"}}, BookShelf{"Other", {"ID-c", "ID-a"}}}));
    LibraryViewModel model;
    model.setSortOption(1);
    model.setSelectedShelf(QStringLiteral("shelf:Shelf"));
    QVERIFY(model.reorderBook(QStringLiteral("a"), QStringLiteral("b")));
    QCOMPARE(storage.load_library_prefs().sort_option, 2);
    QCOMPARE(storage.load_book_order(), global);
    const std::vector<BookShelf> expected{{"Shelf", {"ID-b", "ID-a"}}, {"Other", {"ID-c", "ID-a"}}};
    QCOMPARE(storage.load_shelves(), expected);
    QCOMPARE(entries(model.books(), QStringLiteral("folder")), (QStringList{"b", "a"}));
}

void LibraryViewModelTest::shelf_drag_persists_order_without_changing_selection() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const BookStorage storage(niratan::storage::data_root());
    add_book(storage, "a", 0.0);
    add_book(storage, "b", 0.0);
    const BookShelf first{"First", {"ID-a"}};
    const BookShelf second{"Second", {"ID-b"}};
    const BookShelf third{"Third", {}};
    QVERIFY(storage.save_shelves({first, second, third}));
    LibraryViewModel model;
    model.setSelectedShelf(QStringLiteral("shelf:First"));
    QSignalSpy shelves_changed(&model, &LibraryViewModel::shelvesChanged);
    QSignalSpy selection_changed(&model, &LibraryViewModel::selectionChanged);
    QVERIFY(model.moveShelves({0}, 3));
    const std::vector<BookShelf> expected{second, third, first};
    QCOMPARE(storage.load_shelves(), expected);
    QCOMPARE(entries(model.shelves(), QStringLiteral("name")),
             (QStringList{"Second", "Third", "First"}));
    QCOMPARE(entries(model.books(), QStringLiteral("folder")), (QStringList{"a"}));
    QCOMPARE(model.selected_shelf(), QStringLiteral("shelf:First"));
    QCOMPARE(shelves_changed.count(), 1);
    QCOMPARE(selection_changed.count(), 0);
}

// A failed save is reported through the banner. The in-memory change and the new
// shelf's name are still applied.
void LibraryViewModelTest::a_failed_book_order_write_is_reported() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const BookStorage storage(niratan::storage::data_root());
    add_book(storage, "Story", 0.2);
    add_book(storage, "Other", 0.2);
    LibraryViewModel model;
    QVERIFY(write_corrupt(storage.books_directory() / "book_order.json"));
    model.deleteBook(QStringLiteral("Story"));
    QVERIFY(!model.isImportError());
    QCOMPARE(model.error(), QStringLiteral("Could not save the book order."));
}

void LibraryViewModelTest::a_failed_shelf_write_is_reported() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const BookStorage storage(niratan::storage::data_root());
    add_book(storage, "Story", 0.0);
    LibraryViewModel model;
    QVERIFY(write_corrupt(storage.books_directory() / "shelves.json"));
    QCOMPARE(model.createShelf(QStringLiteral("Shelf")), QStringLiteral("Shelf"));
    QCOMPARE(model.error(), QStringLiteral("Could not save the shelves."));
    QCOMPARE(entries(model.shelves(), QStringLiteral("name")),
             QStringList{QStringLiteral("Shelf")});
}

void LibraryViewModelTest::a_failed_library_prefs_write_is_reported() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const BookStorage storage(niratan::storage::data_root());
    add_book(storage, "Story", 0.0);
    LibraryViewModel model;
    QVERIFY(write_corrupt(storage.app_directory() / "library_prefs.json"));
    model.setSortOption(1);
    QCOMPARE(model.error(), QStringLiteral("Could not save the library settings."));
}

// As the reader's cards do: the book's own title, whatever the shelf calls it.
void LibraryViewModelTest::a_book_names_its_title_and_cover_for_mined_cards() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const BookStorage storage(niratan::storage::data_root());
    BookMetadata book;
    book.id = "ID-Story";
    book.title = book.folder = "Story";
    book.renamed_title = "Renamed";
    book.cover = "Books/Story/cover.jpg";
    QVERIFY(storage.save_metadata(book));
    add_book(storage, "Plain", 0.0);
    const LibraryViewModel model;
    QCOMPARE(model.miningSource(QStringLiteral("Story")),
             (QVariantMap{{"title", "Story"},
                          {"coverPath",
                           QString::fromStdString(
                               (storage.app_directory() / "Books/Story/cover.jpg").string())}}));
    QCOMPARE(model.miningSource(QStringLiteral("Plain")).value("coverPath").toString(), QString());
}

void LibraryViewModelTest::a_failed_metadata_write_is_reported() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const BookStorage storage(niratan::storage::data_root());
    add_book(storage, "Story", 0.0);
    LibraryViewModel model;
    const auto directory = storage.book_directory("Story");
    QVERIFY(directory.has_value());
    QVERIFY(write_corrupt(*directory / "metadata.json"));
    model.renameBook(QStringLiteral("Story"), QStringLiteral("Renamed"));
    QCOMPARE(model.error(), QStringLiteral("Could not save the book details."));
    QCOMPARE(entries(model.books(), QStringLiteral("title")),
             QStringList{QStringLiteral("Renamed")});
}

void LibraryViewModelTest::a_failed_load_normalization_is_reported() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const BookStorage storage(niratan::storage::data_root());
    add_book(storage, "One", 0.0);
    add_book(storage, "Two", 0.0);
    QVERIFY(write_corrupt(storage.books_directory() / "book_order.json"));
    LibraryViewModel model;
    QCOMPARE(model.error(), QStringLiteral("Could not save the book order."));
}

// A book stays when the lower-cased query is in its lower-cased display
// title or stored title; the kept books keep the books' order.
void LibraryViewModelTest::displayed_books_match_the_display_or_stored_title() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const BookStorage storage(niratan::storage::data_root());
    add_titled_book(storage, "plain", "Haru no Umi");
    add_titled_book(storage, "renamed", "Haru no Umi", "Custom");
    add_titled_book(storage, "japanese", "日本語の本");
    add_titled_book(storage, "other", "Other Book");

    LibraryViewModel model;
    QCOMPARE(model.books().size(), 4);
    const struct {
        QString query;
        QStringList folders;
    } cases[] = {
        {QStringLiteral("HARU"), {QStringLiteral("plain"), QStringLiteral("renamed")}},
        {QStringLiteral("umi"), {QStringLiteral("plain"), QStringLiteral("renamed")}},
        {QStringLiteral("  cusTOM "), {QStringLiteral("renamed")}},
        {QStringLiteral("本"), {QStringLiteral("japanese")}},
        {QStringLiteral("book"), {QStringLiteral("other")}},
        {QStringLiteral("o"),
         {QStringLiteral("plain"), QStringLiteral("renamed"), QStringLiteral("other")}},
        {QStringLiteral("zzz"), {}},
    };
    for (const auto& test : cases) {
        QVERIFY(model.setProperty("searchQuery", test.query));
        QVERIFY2(displayed(model) == books_in(model, test.folders),
                 qPrintable(QStringLiteral("query \"%1\" shows %2")
                                .arg(test.query,
                                     entries(displayed(model), QStringLiteral("folder"))
                                         .join(QStringLiteral(", ")))));
    }
}

QTEST_GUILESS_MAIN(LibraryViewModelTest)
#include "tst_library_view_model.moc"
