// SPDX-License-Identifier: GPL-3.0-or-later
//
// The books directory. Layout under the app directory:
//   Books/<folder>/metadata.json    BookMetadata
//   Books/<folder>/bookmark.json    Bookmark
//   Books/<folder>/bookinfo.json    BookInfo
//   Books/<folder>/<epub>           the imported EPUB
//   Books/<folder>/<cover>          the extracted cover image
//   Books/<folder>/sasayaki_playback.json  SasayakiPlaybackData
//   Books/<folder>/sasayaki_match.json     SasayakiMatchData
//   Books/book_order.json           [] of book IDs
//   Books/shelves.json              [] of BookShelf
//   DeletedBooks/<folder>/          a deleted book's metadata.json and reading
//                                   statistics (services/statistics)
//   library_prefs.json              bookshelfSortOption and coverWidth preferences
//
// Import copies the source EPUB into a folder named after the sanitized title,
// reads its title, language, cover and chapter counts, and writes metadata and
// bookinfo. A folder that already exists is reported as a duplicate and left
// alone. The folder is filled under a name of its own ("Books/.importing-<id>",
// never listed as a book) and renamed when complete, so a failure or a crash
// leaves no half-imported book.
//
// Deleting a book keeps its reading statistics, so the totals over all books
// stay what they were. A book is its folder name here as for duplicates: the
// next import into that folder takes the statistics back. While Books has the
// folder, a copy under DeletedBooks is only a leftover and does not count.
//
// Export follows Niratan-win's naming: a chosen destination ending in ".epub"
// that differs from the private file and sits in an existing directory
// receives the EPUB bytes; every other destination is refused without writing.
//
// Folders and stored paths are confined to the app directory with
// storage::resolve_within; a metadata file that cannot be decoded is skipped,
// not repaired. The cover reference is stored relative to the app directory
// ("Books/<folder>/<file>").
//
// sanitize_file_name replaces backslash, slash, colon, asterisk, question mark,
// quote, angle brackets, newlines and control characters with "_" and trims
// whitespace. The result may be empty, which import rejects by using the EPUB
// file name instead.

#pragma once

#include <QDateTime>

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "models/books/book.h"
#include "models/books/library_model.h"

namespace niratan::sasayaki {
struct SasayakiPlaybackData;
struct SasayakiMatchData;
}  // namespace niratan::sasayaki

namespace niratan::books {

std::string sanitize_file_name(std::string_view name);

// Niratan-win's export base name: trim surrounding whitespace, strip every
// trailing ".epub" case-insensitively, replace the characters Windows forbids
// in a file name and control characters with "_", trim again, drop trailing
// dots, and fall back to "book" when nothing is left. The result never contains
// a path separator.
std::string export_base_name(std::string_view title);

enum class ExportOutcome {
    exported,
    invalid_extension,
    missing_source,
    same_as_source,
    missing_directory,
};

struct ExportResult {
    ExportOutcome outcome = ExportOutcome::exported;
    // Empty on success; the reason for a refusal otherwise.
    std::string error;

    bool operator==(const ExportResult&) const = default;
};

// Seconds since 2001-01-01T00:00:00Z, the reference date of the stored JSON
// dates.
double reference_now();

struct ImportResult {
    std::optional<BookMetadata> book;
    // Empty unless the import failed.
    std::string error;
    bool already_exists = false;
};

struct LibraryPrefs {
    int sort_option = 0;
    int cover_width = 160;
};

// A book with the folder that holds its statistics files.
struct StatisticsBook {
    BookMetadata book;
    std::filesystem::path root;
    // False for a deleted book: only its title and statistics are left.
    bool in_library = true;
};

class BookStorage {
   public:
    explicit BookStorage(std::filesystem::path app_directory);

    std::filesystem::path app_directory() const;
    std::filesystem::path books_directory() const;

    // nullopt when the folder is absolute or climbs out of Books.
    std::optional<std::filesystem::path> book_directory(std::string_view folder) const;
    // Whether book_directory(folder) names an existing directory.
    bool has_book_directory(std::string_view folder) const;
    // Takes the book out of the library and deletes its folder except its
    // reading statistics: true when it is gone, including when it never
    // existed; false, with the book still there, for an unsafe folder or when
    // its statistics could not be kept or its folder not moved.
    bool delete_book(std::string_view folder) const;

    // Directories without a readable metadata.json are skipped.
    std::vector<BookMetadata> load_all_books() const;
    // The books of load_all_books(), then the deleted ones whose statistics
    // were kept.
    std::vector<StatisticsBook> load_statistics_books() const;
    // The root of the book of load_statistics_books() with this id. Deleting
    // the book moves it.
    std::optional<std::filesystem::path> statistics_directory(std::string_view book_id) const;
    // Every book load_all_books() returns, in its order, with its bookmark
    // and bookinfo as load_bookmark and load_book_info read them.
    std::vector<LibraryBook> load_library_books() const;
    // The book folder's birth time (QFileInfo::birthTime); nullopt when the
    // folder is missing or unsafe, or the filesystem records no birth time.
    // Reads only.
    std::optional<QDateTime> added_at(const BookMetadata& book) const;
    std::optional<BookMetadata> load_metadata(std::string_view folder) const;
    bool save_metadata(const BookMetadata& book) const;

    std::optional<Bookmark> load_bookmark(std::string_view folder) const;
    bool save_bookmark(std::string_view folder, const Bookmark& bookmark) const;
    // A missing sidecar is empty. A damaged sidecar is not writable.
    std::optional<std::vector<Highlight>> load_highlights(std::string_view folder) const;
    bool save_highlights(std::string_view folder, const std::vector<Highlight>& highlights) const;

    // The Sasayaki sidecars. A missing or undecodable file loads as none.
    std::optional<sasayaki::SasayakiPlaybackData>
    load_sasayaki_playback(std::string_view folder) const;
    bool save_sasayaki_playback(std::string_view folder,
                                const sasayaki::SasayakiPlaybackData& playback) const;
    std::optional<sasayaki::SasayakiMatchData> load_sasayaki_match(std::string_view folder) const;
    // reason, when given, receives why the write failed.
    bool save_sasayaki_match(std::string_view folder, const sasayaki::SasayakiMatchData& match,
                             std::string* reason = nullptr) const;

    std::optional<BookInfo> load_book_info(std::string_view folder) const;
    bool save_book_info(std::string_view folder, const BookInfo& info) const;

    std::optional<std::filesystem::path> epub_path(const BookMetadata& book) const;
    std::optional<std::filesystem::path> cover_path(const BookMetadata& book) const;

    std::vector<std::string> load_book_order() const;
    bool save_book_order(const std::vector<std::string>& order) const;

    std::vector<BookShelf> load_shelves() const;
    bool save_shelves(const std::vector<BookShelf>& shelves) const;

    // 0 = Recent, 1 = Title, 2 = Manual. Missing or invalid values load as Recent.
    // Missing or non-integer cover widths load as 160; integers clamp to 110–240.
    LibraryPrefs load_library_prefs() const;
    // A failed write leaves the damaged or unwritable file untouched and the
    // caller keeping the in-memory change.
    bool save_library_prefs(const LibraryPrefs& prefs) const;

    // Safe on a worker thread while the library is read or changed.
    ImportResult import_book(std::string_view source) const;
    // Removes what imports and deletions cut off by a crash left. Not for use
    // during an import.
    void remove_unfinished_imports() const;

    // Copies the book's private EPUB to a destination ending in ".epub" that
    // differs from the source and sits in an existing directory. Nothing is
    // written when refused.
    ExportResult export_epub(const BookMetadata& book,
                             const std::filesystem::path& destination) const;

   private:
    friend class UnfinishedBook;
    // Where a deleted book's statistics are; nullopt as book_directory.
    std::optional<std::filesystem::path> deleted_directory(std::string_view folder) const;

    std::filesystem::path app_directory_;
    std::filesystem::path books_directory_;
};

// Whether a book folder holds only what an import cut off halfway left before
// folders were filled under a name of their own: at most an EPUB and a cover,
// without the metadata every book has. Anything else in it is the user's.
bool is_cut_off_import(const std::filesystem::path& folder);

// A book being put together under a name of its own in the books directory;
// removed with this object unless it was published.
class UnfinishedBook {
   public:
    explicit UnfinishedBook(const BookStorage& library);
    ~UnfinishedBook();
    UnfinishedBook(const UnfinishedBook&) = delete;
    UnfinishedBook& operator=(const UnfinishedBook&) = delete;

    // Where the EPUB and the cover go. Without room on the disk it does not
    // exist and writing there fails.
    const std::filesystem::path& path() const;
    // Adds the metadata and the statistics kept when the book was deleted, and
    // gives the folder the book's name, in place of a cut-off import. Returns
    // why it failed, or nothing.
    std::string publish(const BookMetadata& book, const BookInfo& info) const;

   private:
    const BookStorage& library_;
    std::filesystem::path path_;
};

}  // namespace niratan::books
