// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/sasayaki/sasayaki.h"
#include "services/books/book_storage.h"
#include "services/storage/json_file.h"

#include "../novels/zip_writer.h"

#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

#include <zip.h>

#include <filesystem>
#include <fstream>
#include <optional>
#include <set>
#include <string>
#include <vector>

using niratan::books::BookInfo;
using niratan::books::Bookmark;
using niratan::books::BookMetadata;
using niratan::books::BookShelf;
using niratan::books::BookStorage;
using niratan::books::sanitize_file_name;

namespace {

using niratan::test::container_xml;
using niratan::test::ZipWriter;

std::filesystem::path make_epub(const QTemporaryDir& directory, const std::string& name,
                                const std::string& title) {
    const std::filesystem::path path = std::filesystem::path(directory.path().toStdString()) / name;
    ZipWriter zip(path);
    zip.add("mimetype", "application/epub+zip");
    zip.add("META-INF/container.xml", container_xml("OEBPS/content.opf"));
    zip.add("OEBPS/content.opf",
            "<?xml version=\"1.0\"?><package xmlns=\"http://www.idpf.org/2007/opf\" "
            "version=\"3.0\"><metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\">"
            "<dc:title>" +
                title +
                "</dc:title><dc:language>ja</dc:language></metadata><manifest>"
                "<item id=\"c\" href=\"text/ch.xhtml\" media-type=\"application/xhtml+xml\"/>"
                "<item id=\"cover\" href=\"images/cover.png\" media-type=\"image/png\" "
                "properties=\"cover-image\"/>"
                "</manifest><spine><itemref idref=\"c\"/></spine></package>");
    zip.add("OEBPS/text/ch.xhtml", "<html><body><p>本文です。</p></body></html>");
    zip.add("OEBPS/images/cover.png", "PNG");
    zip.close();
    return path;
}

std::filesystem::path app_dir(const QTemporaryDir& directory) {
    return std::filesystem::path(directory.path().toStdString()) / "app";
}

}  // namespace

class BookStorageTest : public QObject {
    Q_OBJECT

   private slots:
    void file_names_replace_forbidden_characters();
    void importing_a_book_writes_its_files();
    void importing_the_same_title_reports_a_duplicate();
    void importing_replaces_a_book_cut_off_halfway();
    void importing_a_broken_epub_reports_an_error();
    void metadata_bookmarks_and_info_round_trip();
    void book_order_and_shelves_round_trip();
    void library_preferences_default_and_round_trip();
    void unsafe_folders_are_rejected();
    void books_without_metadata_are_skipped();
    void book_directories_must_exist();
    void deleting_a_book_removes_its_folder();
    void deleting_a_book_keeps_only_its_statistics();
    void sasayaki_sidecars_round_trip();
    void missing_or_undecodable_sasayaki_sidecars_load_as_none();
};

void BookStorageTest::file_names_replace_forbidden_characters() {
    QCOMPARE(sanitize_file_name("a/b\\c:d*e?f\"g<h>i|j"), std::string("a_b_c_d_e_f_g_h_i_j"));
    QCOMPARE(sanitize_file_name("  spaced  "), std::string("spaced"));
    QCOMPARE(sanitize_file_name("line\nbreak"), std::string("line_break"));
    QCOMPARE(sanitize_file_name("日本語"), std::string("日本語"));
}

// The user's last sort option and cover width are restored.
void BookStorageTest::library_preferences_default_and_round_trip() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto root = app_dir(directory);
    const auto path = root / "library_prefs.json";
    const BookStorage storage(root);
    QCOMPARE(storage.load_library_prefs().sort_option, 0);
    QCOMPARE(storage.load_library_prefs().cover_width, 160);

    for (int option : {1, 2, 0}) {
        const int width = 170 + option * 10;
        storage.save_library_prefs({option, width});
        const auto prefs = BookStorage(root).load_library_prefs();
        QCOMPARE(prefs.sort_option, option);
        QCOMPARE(prefs.cover_width, width);
    }
    QVERIFY(niratan::storage::write_json_file(path, QJsonDocument(QJsonObject{})));
    QCOMPARE(storage.load_library_prefs().sort_option, 0);
    QCOMPARE(storage.load_library_prefs().cover_width, 160);
    QVERIFY(niratan::storage::write_json_file(
        path, QJsonDocument(QJsonObject{{QStringLiteral("bookshelfSortOption"), 2}})));
    QCOMPARE(storage.load_library_prefs().sort_option, 2);
    QCOMPARE(storage.load_library_prefs().cover_width, 160);
    QVERIFY(niratan::storage::write_json_file(
        path, QJsonDocument(QJsonObject{{QStringLiteral("bookshelfSortOption"), 3}})));
    QCOMPARE(storage.load_library_prefs().sort_option, 0);

    storage.save_library_prefs({1, 100});
    QCOMPARE(storage.load_library_prefs().cover_width, 110);
    storage.save_library_prefs({1, 250});
    QCOMPARE(storage.load_library_prefs().cover_width, 240);
}

void BookStorageTest::importing_a_book_writes_its_files() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const std::filesystem::path source = make_epub(directory, "source.epub", "My Book");
    BookStorage storage(app_dir(directory));

    const auto result = storage.import_book(source.string());

    QVERIFY2(result.book.has_value(), result.error.c_str());
    QVERIFY(!result.already_exists);
    QCOMPARE(result.book->title, std::string("My Book"));
    QCOMPARE(result.book->folder, std::string("My Book"));
    QCOMPARE(result.book->book_language, std::optional<std::string>{std::string("ja")});
    QVERIFY(result.book->epub.has_value());
    QVERIFY(std::filesystem::exists(app_dir(directory) / "Books" / "My Book" / *result.book->epub));

    const auto cover = storage.cover_path(*result.book);
    QVERIFY(cover.has_value());
    QVERIFY(std::filesystem::exists(*cover));
    QCOMPARE(result.book->cover,
             std::optional<std::string>{std::string("Books/My Book/cover.png")});

    const auto info = storage.load_book_info("My Book");
    QVERIFY(info.has_value());
    QCOMPARE(info->character_count, 4);

    const auto loaded = storage.load_all_books();
    QCOMPARE(loaded.size(), 1u);
    QCOMPARE(loaded.front().id, result.book->id);
}

void BookStorageTest::importing_the_same_title_reports_a_duplicate() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const std::filesystem::path source = make_epub(directory, "source.epub", "Same");
    BookStorage storage(app_dir(directory));

    QVERIFY(storage.import_book(source.string()).book.has_value());
    const auto second = storage.import_book(source.string());

    QVERIFY(!second.book.has_value());
    QVERIFY(second.already_exists);
    QCOMPARE(storage.load_all_books().size(), 1u);
}

// The highlights make the second folder the user's own, not a leftover.
void BookStorageTest::importing_replaces_a_book_cut_off_halfway() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const std::filesystem::path source = make_epub(directory, "source.epub", "Same");
    BookStorage storage(app_dir(directory));
    const auto folder = storage.books_directory() / "Same";
    std::filesystem::create_directories(folder);
    std::ofstream(folder / "source.epub") << "cut off";

    std::ofstream(folder / "highlights.json") << "[]";
    QVERIFY(storage.import_book(source.string()).already_exists);
    QVERIFY(std::filesystem::remove(folder / "highlights.json"));

    QVERIFY(storage.import_book(source.string()).book.has_value());
    QCOMPARE(storage.load_all_books().size(), 1u);
}

void BookStorageTest::importing_a_broken_epub_reports_an_error() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const std::filesystem::path source =
        std::filesystem::path(directory.path().toStdString()) / "broken.epub";
    std::ofstream(source) << "not an epub";
    BookStorage storage(app_dir(directory));

    const auto result = storage.import_book(source.string());

    QVERIFY(!result.book.has_value());
    QVERIFY(!result.error.empty());
    QVERIFY(!std::filesystem::exists(app_dir(directory) / "Books" / "broken"));
}

void BookStorageTest::metadata_bookmarks_and_info_round_trip() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    BookStorage storage(app_dir(directory));

    BookMetadata book;
    book.id = "0F0F0F0F-1111-2222-3333-444444444444";
    book.title = "Title";
    book.folder = "Title";
    book.last_access = 700000000.0;
    std::filesystem::create_directories(app_dir(directory) / "Books" / "Title");
    QVERIFY(storage.save_metadata(book));
    QCOMPARE(storage.load_metadata("Title"), std::optional<BookMetadata>{book});

    Bookmark bookmark;
    bookmark.chapter_index = 2;
    bookmark.progress = 0.5;
    bookmark.character_count = 100;
    QVERIFY(storage.save_bookmark("Title", bookmark));
    QCOMPARE(storage.load_bookmark("Title"), std::optional<Bookmark>{bookmark});

    BookInfo info;
    info.character_count = 100;
    QVERIFY(storage.save_book_info("Title", info));
    QCOMPARE(storage.load_book_info("Title"), std::optional<BookInfo>{info});
}

void BookStorageTest::book_order_and_shelves_round_trip() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    BookStorage storage(app_dir(directory));

    const std::vector<std::string> order{"a", "b"};
    QVERIFY(storage.save_book_order(order));
    QCOMPARE(storage.load_book_order(), order);

    const std::vector<BookShelf> shelves{BookShelf{"Shelf", {"a"}}};
    QVERIFY(storage.save_shelves(shelves));
    QCOMPARE(storage.load_shelves(), shelves);
}

void BookStorageTest::unsafe_folders_are_rejected() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    BookStorage storage(app_dir(directory));

    QVERIFY(!storage.book_directory("../escape").has_value());
    QVERIFY(!storage.book_directory("/absolute").has_value());
    QVERIFY(storage.book_directory("fine").has_value());
    QVERIFY(!storage.load_metadata("../escape").has_value());
    QVERIFY(!storage.save_bookmark("../escape", Bookmark{}));
}

void BookStorageTest::books_without_metadata_are_skipped() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    BookStorage storage(app_dir(directory));
    std::filesystem::create_directories(app_dir(directory) / "Books" / "Empty");
    std::filesystem::create_directories(app_dir(directory) / "Books" / "Damaged");
    std::ofstream(app_dir(directory) / "Books" / "Damaged" / "metadata.json") << "{}";

    QVERIFY(storage.load_all_books().empty());
}

void BookStorageTest::book_directories_must_exist() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    BookStorage storage(app_dir(directory));
    std::filesystem::create_directories(app_dir(directory) / "Books" / "Title");
    std::ofstream(app_dir(directory) / "Books" / "File") << "{}";

    QVERIFY(storage.has_book_directory("Title"));
    QVERIFY(!storage.has_book_directory("Missing"));
    QVERIFY(!storage.has_book_directory("File"));
    QVERIFY(!storage.has_book_directory("../escape"));
}

void BookStorageTest::deleting_a_book_removes_its_folder() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    BookStorage storage(app_dir(directory));
    const auto folder = app_dir(directory) / "Books" / "Title";
    std::filesystem::create_directories(folder / "images");
    std::ofstream(folder / "metadata.json") << "{}";

    QVERIFY(storage.delete_book("Title"));
    QVERIFY(!std::filesystem::exists(folder));
    QVERIFY(std::filesystem::exists(app_dir(directory) / "Books"));
    QVERIFY(storage.delete_book("Title"));
    QVERIFY(!storage.delete_book("../escape"));
    QVERIFY(!storage.delete_book(""));
    QVERIFY(!storage.delete_book("."));
    QVERIFY(std::filesystem::exists(app_dir(directory) / "Books"));
}

void BookStorageTest::deleting_a_book_keeps_only_its_statistics() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const std::filesystem::path source = make_epub(directory, "source.epub", "Title");
    const auto root = app_dir(directory);
    const BookStorage storage(root);
    const auto book = root / "Books" / "Title";
    const auto kept = root / "DeletedBooks" / "Title";
    const auto import_again = [&] { return storage.import_book(source.string()).book.has_value(); };
    const auto files = [](const std::filesystem::path& folder) {
        std::set<std::string> names;
        for (const auto& entry : std::filesystem::directory_iterator(folder)) {
            names.insert(entry.path().filename().string());
        }
        return names;
    };
    QVERIFY(import_again());
    std::ofstream(book / "statistics_sessions.json") << "first";
    std::ofstream(book / "highlights.json") << "[]";

    // A book whose statistics cannot be kept is not deleted.
    std::ofstream(root / "DeletedBooks") << "a file in the way";
    QVERIFY(!storage.delete_book("Title"));
    QVERIFY(std::filesystem::exists(book / "statistics_sessions.json"));
    std::filesystem::remove(root / "DeletedBooks");

    QVERIFY(storage.delete_book("Title"));
    QCOMPARE(files(kept), (std::set<std::string>{"metadata.json", "statistics_sessions.json"}));
    QVERIFY(storage.load_all_books().empty());
    const auto deleted = storage.load_statistics_books();
    QCOMPARE(deleted.size(), 1u);
    QVERIFY(!deleted.front().in_library);
    QCOMPARE(deleted.front().root, kept);

    QVERIFY(import_again());
    QVERIFY(std::filesystem::exists(book / "statistics_sessions.json"));
    QVERIFY(!std::filesystem::exists(book / "highlights.json"));
    QVERIFY(!std::filesystem::exists(kept));

    // A removal cut off half-way hides no statistics and blocks no title.
    std::filesystem::create_directories(book / "images" / "locked");
    std::filesystem::permissions(
        book / "images", std::filesystem::perms::owner_read | std::filesystem::perms::owner_exec);
    QVERIFY(storage.delete_book("Title"));
    QVERIFY(storage.load_all_books().empty());
    QCOMPARE(storage.load_statistics_books().size(), 1u);
    for (const auto& left : std::filesystem::directory_iterator(root / "Books")) {
        std::filesystem::permissions(left.path() / "images", std::filesystem::perms::owner_all);
    }
    storage.remove_unfinished_imports();
    QVERIFY(std::filesystem::is_empty(root / "Books"));
    QVERIFY(import_again());

    // What an interrupted delete or import left counts only once.
    std::filesystem::copy(book, kept, std::filesystem::copy_options::recursive);
    QCOMPARE(storage.load_statistics_books().size(), 1u);
    QVERIFY(storage.delete_book("Title"));
    QCOMPARE(files(kept), (std::set<std::string>{"metadata.json", "statistics_sessions.json"}));
}

void BookStorageTest::sasayaki_sidecars_round_trip() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    BookStorage storage(app_dir(directory));
    const auto folder = app_dir(directory) / "Books" / "Title";
    std::filesystem::create_directories(folder);

    niratan::sasayaki::SasayakiPlaybackData playback;
    playback.last_position = 12.5;
    playback.delay = -0.25;
    playback.rate = 1.5F;
    playback.audio_bookmark = QByteArray("/music/book.m4b");
    QVERIFY(storage.save_sasayaki_playback("Title", playback));
    QVERIFY(std::filesystem::exists(folder / "sasayaki_playback.json"));
    QCOMPARE(storage.load_sasayaki_playback("Title"),
             std::optional<niratan::sasayaki::SasayakiPlaybackData>{playback});

    niratan::sasayaki::SasayakiMatchData match;
    niratan::sasayaki::SasayakiMatch entry;
    entry.id = "1";
    entry.start_time = 1.0;
    entry.end_time = 2.0;
    entry.text = "text";
    entry.chapter_index = 3;
    entry.start = 10;
    entry.length = 4;
    match.matches.push_back(entry);
    match.unmatched = 2;
    QVERIFY(storage.save_sasayaki_match("Title", match));
    QVERIFY(std::filesystem::exists(folder / "sasayaki_match.json"));
    QCOMPARE(storage.load_sasayaki_match("Title"),
             std::optional<niratan::sasayaki::SasayakiMatchData>{match});

    QVERIFY(!storage.save_sasayaki_playback("../escape", playback));
    std::string reason;
    QVERIFY(!storage.save_sasayaki_match("../escape", match, &reason));
}

void BookStorageTest::missing_or_undecodable_sasayaki_sidecars_load_as_none() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    BookStorage storage(app_dir(directory));
    const auto folder = app_dir(directory) / "Books" / "Title";
    std::filesystem::create_directories(folder);

    QVERIFY(!storage.load_sasayaki_playback("Title").has_value());
    QVERIFY(!storage.load_sasayaki_match("Title").has_value());

    std::ofstream(folder / "sasayaki_playback.json") << "{ damaged";
    std::ofstream(folder / "sasayaki_match.json") << R"({"matches": 3})";
    QVERIFY(!storage.load_sasayaki_playback("Title").has_value());
    QVERIFY(!storage.load_sasayaki_match("Title").has_value());
}

QTEST_APPLESS_MAIN(BookStorageTest)
#include "tst_book_storage.moc"
