// SPDX-License-Identifier: GPL-3.0-or-later
//
// The bookshelf view model's shelf-column counts, following
// Features/Bookshelf/LibraryShelfSidebar.swift (LibraryShelfSmartRow.count,
// drawn as each row's badge) and NativeMac/NativeReuseViews.swift
// (NativeBookshelfReuseView.shelfSmartRows: All Books, Currently Reading and
// Unshelved, each counted with BookshelfViewModel.bookCount(for:)).
// Reordering follows ShelfView.reorderBook and BookshelfViewModel.moveBook,
// moveShelves, persistManualBookOrder and saveShelves.
// The search and the selection title follow the LibraryPage.qml properties
// they replace (searchQuery, trimmedQuery, isFiltered, displayedBooks,
// selectionTitle), which follow NativeMac/NativeReuseViews.swift
// displayedSection and shelfTitle.
#include "models/books/book.h"
#include "services/books/book_storage.h"
#include "services/storage/app_paths.h"
#include "viewmodels/library/library_view_model.h"

#include <QFile>
#include <QVariantList>
#include <QSignalSpy>
#include <QTest>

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
    void smart_counts_follow_the_library();
    void smart_counts_change_with_shelf_membership();
    void shelf_for_book_follows_moves();
    void smart_counts_drop_a_book_marked_read();
    void drop_accepts_a_mixed_epub_drag();
    void drop_imports_only_epub_files();
    void drop_skips_duplicates_and_reports_failures_by_name();
    void export_commands_copy_and_report();
    void book_drag_persists_manual_order_data();
    void book_drag_persists_manual_order();
    void named_shelf_drag_persists_only_its_order();
    void shelf_drag_persists_order_without_changing_selection();
    void a_failed_book_order_write_is_reported();
    void a_failed_shelf_write_is_reported();
    void a_failed_library_prefs_write_is_reported();
    void a_failed_metadata_write_is_reported();
    void a_failed_load_normalization_is_reported();
    void search_query_trims_white_space();
    void displayed_books_are_the_books_without_a_query();
    void displayed_books_match_the_display_or_stored_title();
    void displayed_books_follow_the_books_while_filtered();
    void selection_title_names_the_selected_shelf();
};

// All counts every book, Currently Reading only 0 < progress < 0.999, and
// Unshelved the books on no shelf.
void LibraryViewModelTest::smart_counts_follow_the_library() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const BookStorage storage(niratan::storage::data_root());
    add_book(storage, "reading", 0.5);
    add_book(storage, "finished", 1.0);
    add_book(storage, "unread", 0.0);
    QVERIFY(storage.save_shelves({BookShelf{"Shelf", {"ID-reading"}}}));

    LibraryViewModel model;
    const QVariantMap counts = model.property("smartCounts").toMap();
    QCOMPARE(counts.value(QStringLiteral("all")).toInt(), 3);
    QCOMPARE(counts.value(QStringLiteral("reading")).toInt(), 1);
    QCOMPARE(counts.value(QStringLiteral("unshelved")).toInt(), 2);
}

// Moving a book onto a shelf lowers Unshelved and notifies through
// booksChanged, the counts' change signal.
void LibraryViewModelTest::smart_counts_change_with_shelf_membership() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const BookStorage storage(niratan::storage::data_root());
    add_book(storage, "first", 0.2);
    add_book(storage, "second", 0.0);
    QVERIFY(storage.save_shelves({BookShelf{"Shelf", {}}}));

    LibraryViewModel model;
    QCOMPARE(model.property("smartCounts").toMap().value(QStringLiteral("unshelved")).toInt(), 2);

    QSignalSpy changed(&model, &LibraryViewModel::booksChanged);
    model.moveBookToShelf(QStringLiteral("second"), QStringLiteral("Shelf"));
    QVERIFY(changed.count() > 0);
    const QVariantMap counts = model.property("smartCounts").toMap();
    QCOMPARE(counts.value(QStringLiteral("all")).toInt(), 2);
    QCOMPARE(counts.value(QStringLiteral("reading")).toInt(), 1);
    QCOMPARE(counts.value(QStringLiteral("unshelved")).toInt(), 1);
}

// shelfForBook names the first shelf holding the book, as
// BookshelfViewModel.shelfName(containing:) does, and follows moves; None and
// an unknown folder give an empty name.
void LibraryViewModelTest::shelf_for_book_follows_moves() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const BookStorage storage(niratan::storage::data_root());
    add_book(storage, "a", 0.0);
    add_book(storage, "b", 0.0);
    add_book(storage, "c", 0.0);
    QVERIFY(storage.save_shelves(
        {BookShelf{"Novel", {"ID-a", "ID-b", "ID-c"}}, BookShelf{"Other", {"ID-c"}}}));

    LibraryViewModel model;
    QCOMPARE(model.shelfForBook(QStringLiteral("a")), QStringLiteral("Novel"));
    QCOMPARE(model.shelfForBook(QStringLiteral("c")), QStringLiteral("Novel"));
    model.moveBookToShelf(QStringLiteral("a"), QStringLiteral("Other"));
    QCOMPARE(model.shelfForBook(QStringLiteral("a")), QStringLiteral("Other"));
    QCOMPARE(model.shelfForBook(QStringLiteral("b")), QStringLiteral("Novel"));
    model.moveBookToShelf(QStringLiteral("a"), QString());
    QCOMPARE(model.shelfForBook(QStringLiteral("a")), QString());
    QCOMPARE(model.shelfForBook(QStringLiteral("b")), QStringLiteral("Novel"));
    QCOMPARE(model.shelfForBook(QStringLiteral("missing")), QString());
}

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

// BookshelfFileDropTarget.accepts accepts a mixed drag when at least one file
// is an EPUB, whatever the case of its extension.
void LibraryViewModelTest::drop_accepts_a_mixed_epub_drag() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    LibraryViewModel model;
    QVERIFY(model.acceptsDrop({QUrl::fromLocalFile(QStringLiteral("/tmp/A.EPUB")),
                               QUrl::fromLocalFile(QStringLiteral("/tmp/notes.txt"))}));
    QVERIFY(!model.acceptsDrop({QUrl::fromLocalFile(QStringLiteral("/tmp/notes.txt"))}));
    QVERIFY(!model.acceptsDrop({}));
    QVERIFY(!model.acceptsDrop({QUrl::fromLocalFile(QStringLiteral("/tmp/plain-epub"))}));
}

// importDroppedEPUBs keeps the EPUB URLs in dropped order and does nothing
// when none remain.
void LibraryViewModelTest::drop_imports_only_epub_files() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const QString first = root.path() + QStringLiteral("/First.epub");
    const QString second = root.path() + QStringLiteral("/Second.epub");
    QVERIFY(niratan::test::write_epub(first.toStdString(), "First", "一", "二"));
    QVERIFY(niratan::test::write_epub(second.toStdString(), "Second", "三", "四"));
    const QString notes = root.path() + QStringLiteral("/notes.txt");
    QFile notes_file(notes);
    QVERIFY(notes_file.open(QIODevice::WriteOnly));
    notes_file.write("not an epub");
    notes_file.close();

    LibraryViewModel model;
    QSignalSpy errors(&model, &LibraryViewModel::errorChanged);
    QVERIFY(model.importDroppedEPUBs(
        {QUrl::fromLocalFile(notes), QUrl::fromLocalFile(first), QUrl::fromLocalFile(second)}));
    QCOMPARE(model.property("bookCount").toInt(), 2);
    QCOMPARE(errors.count(), 0);
    QVERIFY(!model.importDroppedEPUBs({QUrl::fromLocalFile(notes)}));
    QCOMPARE(model.property("bookCount").toInt(), 2);
    QCOMPARE(errors.count(), 0);
}

// processImport skips an existing title silently; a real failure is reported
// by file name after the other files were attempted.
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
    QVERIFY(model.importDroppedEPUBs({QUrl::fromLocalFile(same), QUrl::fromLocalFile(same)}));
    QCOMPARE(model.property("bookCount").toInt(), 1);
    QCOMPARE(model.error(), QString());

    QVERIFY(model.importDroppedEPUBs({QUrl::fromLocalFile(broken), QUrl::fromLocalFile(good)}));
    QCOMPARE(model.property("bookCount").toInt(), 2);
    QVERIFY(model.error().contains(QStringLiteral("broken.epub")));
    QVERIFY(model.isImportError());
}

// ExportNovelAsync names the file from the display title, copies the EPUB and
// reports success; a refused destination reports an error and changes nothing.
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

// B3: BookshelfViewModel's save call sites report a failed write through the
// existing banner. The in-memory change and createShelf's name stay as Swift
// writes them.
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

// The query keeps the field's raw text; the trimmed query drops leading and
// trailing white space, U+3000 and U+00A0 included, and filters only when
// something remains. The same text again changes nothing.
void LibraryViewModelTest::search_query_trims_white_space() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    LibraryViewModel model;
    QCOMPARE(model.property("searchQuery").toString(), QString());
    QCOMPARE(model.property("trimmedSearchQuery").toString(), QString());
    QCOMPARE(model.property("searchFiltered").toBool(), false);

    QSignalSpy changed(&model, &LibraryViewModel::searchQueryChanged);
    const struct {
        QString query;
        QString trimmed;
    } cases[] = {
        {QStringLiteral("  ab  "), QStringLiteral("ab")},
        {QStringLiteral("\u3000本\u3000"), QStringLiteral("本")},
        {QStringLiteral("\u00a0x y\u00a0"), QStringLiteral("x y")},
        {QStringLiteral(" \t\n"), QString()},
        {QStringLiteral("plain"), QStringLiteral("plain")},
    };
    int expected_signals = 0;
    for (const auto& test : cases) {
        QVERIFY(model.setProperty("searchQuery", test.query));
        QCOMPARE(model.property("searchQuery").toString(), test.query);
        QCOMPARE(model.property("trimmedSearchQuery").toString(), test.trimmed);
        QCOMPARE(model.property("searchFiltered").toBool(), !test.trimmed.isEmpty());
        ++expected_signals;
        QCOMPARE(changed.count(), expected_signals);
    }

    QVERIFY(model.setProperty("searchQuery", QStringLiteral("plain")));
    QCOMPARE(changed.count(), expected_signals);
}

void LibraryViewModelTest::displayed_books_are_the_books_without_a_query() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const BookStorage storage(niratan::storage::data_root());
    add_titled_book(storage, "a", "Haru no Umi");
    add_titled_book(storage, "b", "Natsu");
    add_titled_book(storage, "c", "Aki");

    LibraryViewModel model;
    QCOMPARE(model.books().size(), 3);
    QCOMPARE(displayed(model), model.books());

    QVERIFY(model.setProperty("searchQuery", QStringLiteral("   ")));
    QCOMPARE(displayed(model), model.books());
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

// While a query is active the result follows the books: a new sort order, a
// shelf selection and a rename all reach it, each with displayedBooksChanged;
// a change of the trimmed query notifies too, while the same query again or a
// change of the surrounding white space alone does not.
void LibraryViewModelTest::displayed_books_follow_the_books_while_filtered() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const BookStorage storage(niratan::storage::data_root());
    add_titled_book(storage, "a", "Haru A");
    add_titled_book(storage, "b", "Other");
    add_titled_book(storage, "c", "Haru C", "Before Haru");
    QVERIFY(storage.save_shelves({BookShelf{"Shelf", {"ID-c"}}}));

    LibraryViewModel model;
    QSignalSpy shown(&model, &LibraryViewModel::displayedBooksChanged);
    QVERIFY(model.setProperty("searchQuery", QStringLiteral("haru")));
    QCOMPARE(shown.count(), 1);
    const QStringList haru{QStringLiteral("a"), QStringLiteral("c")};
    QCOMPARE(displayed(model), books_in(model, haru));

    shown.clear();
    model.setSortOption(static_cast<int>(niratan::books::SortOption::title));
    QVERIFY(shown.count() > 0);
    QCOMPARE(entries(displayed(model), QStringLiteral("folder")),
             QStringList({QStringLiteral("c"), QStringLiteral("a")}));
    QCOMPARE(displayed(model), books_in(model, haru));

    shown.clear();
    model.setSelectedShelf(QStringLiteral("shelf:Shelf"));
    QVERIFY(shown.count() > 0);
    QCOMPARE(entries(displayed(model), QStringLiteral("folder")),
             QStringList({QStringLiteral("c")}));

    model.setSelectedShelf(QStringLiteral("all"));
    shown.clear();
    model.renameBook(QStringLiteral("b"), QStringLiteral("Haru B"));
    QVERIFY(shown.count() > 0);
    QCOMPARE(displayed(model),
             books_in(model, {QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")}));

    shown.clear();
    QSignalSpy books(&model, &LibraryViewModel::booksChanged);
    model.refresh();
    QCOMPARE(shown.count(), books.count());

    shown.clear();
    QVERIFY(model.setProperty("searchQuery", QStringLiteral("haru")));
    QCOMPARE(shown.count(), 0);
    QSignalSpy query(&model, &LibraryViewModel::searchQueryChanged);
    QVERIFY(model.setProperty("searchQuery", QStringLiteral("haru ")));
    QCOMPARE(query.count(), 1);
    QCOMPARE(shown.count(), 0);
    QVERIFY(model.setProperty("searchQuery", QStringLiteral(" haru")));
    QCOMPARE(query.count(), 2);
    QCOMPARE(shown.count(), 0);
    QVERIFY(model.setProperty("searchQuery", QStringLiteral("har")));
    QCOMPARE(shown.count(), 1);
}

// shelfTitle: the smart selections by name, a user shelf by its own name, and
// an unknown shelf through the fallback to All Books.
void LibraryViewModelTest::selection_title_names_the_selected_shelf() {
    niratan::test::TempDataRoot root;
    QVERIFY(root.isValid());
    const BookStorage storage(niratan::storage::data_root());
    add_titled_book(storage, "a", "A");
    QVERIFY(storage.save_shelves({BookShelf{"My shelf:1", {"ID-a"}}}));

    LibraryViewModel model;
    QCOMPARE(model.property("selectionTitle").toString(), QStringLiteral("All Books"));
    QSignalSpy changed(&model, &LibraryViewModel::selectionChanged);
    const struct {
        QString selection;
        QString title;
    } cases[] = {
        {QStringLiteral("reading"), QStringLiteral("Currently Reading")},
        {QStringLiteral("unshelved"), QStringLiteral("Unshelved")},
        {QStringLiteral("shelf:My shelf:1"), QStringLiteral("My shelf:1")},
        {QStringLiteral("shelf:Missing"), QStringLiteral("All Books")},
    };
    for (const auto& test : cases) {
        changed.clear();
        model.setSelectedShelf(test.selection);
        QVERIFY(changed.count() > 0);
        QCOMPARE(model.property("selectionTitle").toString(), test.title);
    }
}

QTEST_GUILESS_MAIN(LibraryViewModelTest)
#include "tst_library_view_model.moc"
