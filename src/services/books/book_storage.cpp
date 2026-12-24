// SPDX-License-Identifier: GPL-3.0-or-later

#include "book_storage.h"

#include <QChar>
#include <QFileInfo>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QUuid>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <fstream>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "models/json_fields.h"
#include "models/sasayaki/sasayaki.h"
#include "services/novels/epub_book.h"
#include "services/reader/book_session.h"
#include "services/statistics/statistics_storage.h"
#include "services/storage/app_paths.h"
#include "services/storage/json_file.h"

namespace niratan::books {
namespace {

constexpr const char* kMetadataFile = "metadata.json";
constexpr const char* kBookmarkFile = "bookmark.json";
constexpr const char* kSasayakiPlaybackFile = "sasayaki_playback.json";
constexpr const char* kSasayakiMatchFile = "sasayaki_match.json";
constexpr const char* kBookInfoFile = "bookinfo.json";
constexpr const char* kBookOrderFile = "book_order.json";
constexpr const char* kShelvesFile = "shelves.json";
// A book being imported, until its folder takes the book's name, or one being
// deleted.
constexpr std::string_view kUnfinishedPrefix = ".importing-";
constexpr const char* kDeletedBooksFolder = "DeletedBooks";
constexpr const char* kLibraryPrefsFile = "library_prefs.json";
constexpr auto kBookshelfSortOption = "bookshelfSortOption";
constexpr auto kCoverWidth = "coverWidth";

// Foundation's reference date, 2001-01-01T00:00:00Z.
constexpr double kReferenceDateOffset = 978307200.0;

// Match Niratan's folder names across platforms. Replace separators, newlines
// and control characters within each file name component.
bool is_forbidden_character(QChar character) {
    static const QString forbidden = QStringLiteral("\\/:*?\"<>|");
    return forbidden.contains(character) || character.category() == QChar::Other_Control ||
        character == QChar(0x2028) || character == QChar(0x2029);
}

// A missing or damaged sidecar is indistinguishable to the library: both mean
// the stored value is unavailable, and the bytes stay on disk untouched.
std::optional<QJsonDocument> read_document(const std::filesystem::path& path) {
    const storage::JsonReadResult read = storage::read_json_file(path);
    if (read.status != storage::JsonReadStatus::success) {
        return std::nullopt;
    }
    return read.document;
}

void remove_folder(const std::filesystem::path& folder) {
    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

// A new folder name in `books` that is never listed as a book.
std::filesystem::path unfinished_folder(const std::filesystem::path& books) {
    return books /
        (std::string(kUnfinishedPrefix) +
         QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString());
}

// Copies the statistics files `from` has; false when one could not be copied.
bool copy_statistics(const std::filesystem::path& from, const std::filesystem::path& to) {
    for (const std::string_view name :
         {statistics::statistics_sessions_file_name(), statistics::statistics_daily_file_name()}) {
        std::error_code error;
        if (std::filesystem::exists(from / name, error)) {
            std::filesystem::copy_file(from / name, to / name, error);
        }
        if (error) {
            return false;
        }
    }
    return true;
}

// The books whose folders are in `directory`, by folder name. Folders without
// a readable metadata.json and unfinished imports are skipped.
std::vector<BookMetadata> read_books(const std::filesystem::path& directory) {
    std::error_code error;
    std::vector<std::filesystem::path> folders;
    std::filesystem::directory_iterator iterator(directory, error);
    const std::filesystem::directory_iterator end;
    while (!error && iterator != end) {
        std::error_code type_error;
        if (iterator->is_directory(type_error) &&
            !iterator->path().filename().string().starts_with(kUnfinishedPrefix)) {
            folders.push_back(iterator->path());
        }
        iterator.increment(error);
    }

    std::sort(folders.begin(), folders.end(),
              [](const std::filesystem::path& left, const std::filesystem::path& right) {
                  return left.filename().string() < right.filename().string();
              });

    std::vector<BookMetadata> books;
    books.reserve(folders.size());
    for (const std::filesystem::path& folder : folders) {
        // Reading the file directly instead of through load_metadata keeps a
        // folder name that book_directory would reject out of the loop.
        const std::optional<QJsonDocument> document = read_document(folder / kMetadataFile);
        if (!document.has_value()) {
            continue;
        }
        if (std::optional<BookMetadata> book = book_metadata_from_json(*document)) {
            books.push_back(std::move(*book));
        }
    }
    return books;
}

// Copies the package's cover image next to the EPUB and returns the reference
// stored in metadata: relative to the app directory, so the library stays
// relocatable. An absent or unreadable cover leaves the field empty.
std::optional<std::string> import_cover(const novels::EpubBook& book,
                                        const std::filesystem::path& folder,
                                        std::string_view folder_name) {
    const novels::EpubMetadata& metadata = book.metadata();
    if (!metadata.cover_href.has_value()) {
        return std::nullopt;
    }

    const std::string file_name = std::filesystem::path(*metadata.cover_href).filename().string();
    if (file_name.empty() || file_name == "." || file_name == "..") {
        return std::nullopt;
    }

    const std::optional<std::string> bytes = book.read(*metadata.cover_href);
    if (!bytes.has_value()) {
        return std::nullopt;
    }

    const std::filesystem::path destination = folder / file_name;
    std::ofstream output(destination, std::ios::binary | std::ios::trunc);
    if (!output) {
        return std::nullopt;
    }
    output.write(bytes->data(), static_cast<std::streamsize>(bytes->size()));
    output.close();
    if (!output) {
        std::error_code ignored;
        std::filesystem::remove(destination, ignored);
        return std::nullopt;
    }
    return "Books/" + std::string(folder_name) + "/" + file_name;
}

// Reads one file of a book folder; nullopt when the folder is outside the
// library or the file is missing or damaged.
std::optional<QJsonDocument> read_book_document(const BookStorage& library, std::string_view folder,
                                                const char* file) {
    const std::optional<std::filesystem::path> directory = library.book_directory(folder);
    if (!directory.has_value()) {
        return std::nullopt;
    }
    return read_document(*directory / file);
}

// Writes one file of a book folder; false when the folder is outside the
// library or the write fails.
bool write_book_document(const BookStorage& library, std::string_view folder, const char* file,
                         const QJsonDocument& document) {
    const std::optional<std::filesystem::path> directory = library.book_directory(folder);
    if (!directory.has_value()) {
        return false;
    }
    return storage::write_json_file(*directory / file, document);
}

}  // namespace

std::string sanitize_file_name(std::string_view name) {
    const QString source = json::text(name);
    QString sanitized;
    sanitized.reserve(source.size());
    for (const QChar character : source) {
        sanitized.append(is_forbidden_character(character) ? QLatin1Char('_') : character);
    }
    return json::to_utf8(sanitized.trimmed());
}

std::string export_base_name(std::string_view title) {
    QString value = json::text(title).trimmed();
    // Every trailing ".epub" goes, not only the last one.
    const QString suffix = QStringLiteral(".epub");
    while (value.endsWith(suffix, Qt::CaseInsensitive)) {
        value.chop(suffix.size());
    }
    // Windows' invalid file-name characters (plus the control range), so export
    // names match Niratan-win.
    static const QString forbidden = QStringLiteral("\"<>|:*?\\/");
    QString sanitized;
    sanitized.reserve(value.size());
    for (const QChar character : value) {
        const bool invalid = forbidden.contains(character) || character.unicode() < 0x20;
        sanitized.append(invalid ? QLatin1Char('_') : character);
    }
    value = sanitized.trimmed();
    while (value.endsWith(QLatin1Char('.'))) {
        value.chop(1);
    }
    if (value.trimmed().isEmpty()) {
        return "book";
    }
    return json::to_utf8(value);
}

double reference_now() {
    const double seconds =
        std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
    return seconds - kReferenceDateOffset;
}

BookStorage::BookStorage(std::filesystem::path app_directory)
    : app_directory_(std::move(app_directory)), books_directory_(app_directory_ / "Books") {}

std::filesystem::path BookStorage::app_directory() const {
    return app_directory_;
}
std::filesystem::path BookStorage::books_directory() const {
    return books_directory_;
}

std::optional<std::filesystem::path> BookStorage::deleted_directory(std::string_view folder) const {
    if (folder.empty()) {
        return std::nullopt;
    }
    return storage::resolve_within(app_directory_ / kDeletedBooksFolder, folder);
}

std::optional<std::filesystem::path> BookStorage::book_directory(std::string_view folder) const {
    if (folder.empty()) {
        return std::nullopt;
    }
    return storage::resolve_within(books_directory_, folder);
}

std::vector<BookMetadata> BookStorage::load_all_books() const {
    std::error_code error;
    std::filesystem::create_directories(books_directory_, error);
    return read_books(books_directory_);
}

std::vector<StatisticsBook> BookStorage::load_statistics_books() const {
    std::vector<StatisticsBook> books;
    for (BookMetadata& book : load_all_books()) {
        if (auto root = book_directory(book.folder)) {
            books.push_back({std::move(book), std::move(*root), true});
        }
    }
    for (BookMetadata& book : read_books(app_directory_ / kDeletedBooksFolder)) {
        auto root = deleted_directory(book.folder);
        if (root && !has_book_directory(book.folder)) {
            books.push_back({std::move(book), std::move(*root), false});
        }
    }
    return books;
}

std::vector<LibraryBook> BookStorage::load_library_books() const {
    const std::vector<BookMetadata> metadata = load_all_books();
    std::vector<LibraryBook> books;
    books.reserve(metadata.size());
    for (const BookMetadata& book : metadata) {
        LibraryBook entry;
        entry.metadata = book;
        entry.bookmark = load_bookmark(book.folder);
        entry.book_info = load_book_info(book.folder);
        books.push_back(std::move(entry));
    }
    return books;
}

std::optional<std::filesystem::path>
BookStorage::statistics_directory(std::string_view book_id) const {
    for (StatisticsBook& entry : load_statistics_books()) {
        if (entry.book.id == book_id) {
            return std::move(entry.root);
        }
    }
    return std::nullopt;
}

std::optional<QDateTime> BookStorage::added_at(const BookMetadata& book) const {
    const std::optional<std::filesystem::path> directory = book_directory(book.folder);
    if (!directory.has_value()) {
        return std::nullopt;
    }
    const QFileInfo info(QString::fromStdString(directory->string()));
    if (!info.isDir()) {
        return std::nullopt;
    }
    const QDateTime born = info.birthTime();
    if (!born.isValid()) {
        return std::nullopt;
    }
    return born;
}

std::optional<BookMetadata> BookStorage::load_metadata(std::string_view folder) const {
    const std::optional<QJsonDocument> document = read_book_document(*this, folder, kMetadataFile);
    if (!document.has_value()) {
        return std::nullopt;
    }
    return book_metadata_from_json(*document);
}

bool BookStorage::save_metadata(const BookMetadata& book) const {
    return write_book_document(*this, book.folder, kMetadataFile, book_metadata_to_json(book));
}

std::optional<Bookmark> BookStorage::load_bookmark(std::string_view folder) const {
    const std::optional<QJsonDocument> document = read_book_document(*this, folder, kBookmarkFile);
    if (!document.has_value()) {
        return std::nullopt;
    }
    return bookmark_from_json(*document);
}

bool BookStorage::save_bookmark(std::string_view folder, const Bookmark& bookmark) const {
    return write_book_document(*this, folder, kBookmarkFile, bookmark_to_json(bookmark));
}

bool BookStorage::has_book_directory(std::string_view folder) const {
    const std::optional<std::filesystem::path> directory = book_directory(folder);
    std::error_code error;
    return directory.has_value() && std::filesystem::is_directory(*directory, error);
}

bool BookStorage::delete_book(std::string_view folder) const {
    const std::optional<std::filesystem::path> directory = book_directory(folder);
    if (!directory.has_value()) {
        return false;
    }
    // A folder of "." resolves to Books itself.
    const std::filesystem::path relative = directory->lexically_relative(books_directory_);
    if (relative.empty() || relative == ".") {
        return false;
    }
    std::error_code error;
    if (statistics::has_statistics(*directory)) {
        const auto kept = deleted_directory(folder);
        if (!kept) {
            return false;
        }
        remove_folder(*kept);
        std::filesystem::create_directories(*kept, error);
        if (error || !copy_statistics(*directory, *kept) ||
            !std::filesystem::copy_file(*directory / kMetadataFile, *kept / kMetadataFile, error)) {
            return false;
        }
    }
    // Off the shelf in one step: a removal cut off half-way would leave a folder
    // that is no book, blocks its title and hides the statistics just kept.
    // remove_unfinished_imports takes away what is left of it.
    const std::filesystem::path removed = unfinished_folder(books_directory_);
    std::filesystem::rename(*directory, removed, error);
    if (error) {
        return error == std::errc::no_such_file_or_directory;
    }
    remove_folder(removed);
    return true;
}

std::optional<sasayaki::SasayakiPlaybackData>
BookStorage::load_sasayaki_playback(std::string_view folder) const {
    const std::optional<QJsonDocument> document =
        read_book_document(*this, folder, kSasayakiPlaybackFile);
    if (!document.has_value()) {
        return std::nullopt;
    }
    return sasayaki::playback_data_from_json(*document);
}

bool BookStorage::save_sasayaki_playback(std::string_view folder,
                                         const sasayaki::SasayakiPlaybackData& playback) const {
    return write_book_document(*this, folder, kSasayakiPlaybackFile,
                               sasayaki::playback_data_to_json(playback));
}

std::optional<sasayaki::SasayakiMatchData>
BookStorage::load_sasayaki_match(std::string_view folder) const {
    const std::optional<QJsonDocument> document =
        read_book_document(*this, folder, kSasayakiMatchFile);
    if (!document.has_value()) {
        return std::nullopt;
    }
    return sasayaki::match_data_from_json(*document);
}

bool BookStorage::save_sasayaki_match(std::string_view folder,
                                      const sasayaki::SasayakiMatchData& match,
                                      std::string* reason) const {
    const std::optional<std::filesystem::path> directory = book_directory(folder);
    if (!directory.has_value()) {
        if (reason != nullptr) {
            *reason = "the book folder is outside the library";
        }
        return false;
    }
    return storage::write_json_file(*directory / kSasayakiMatchFile,
                                    sasayaki::match_data_to_json(match), reason);
}

std::optional<std::vector<Highlight>> BookStorage::load_highlights(std::string_view folder) const {
    const auto directory = book_directory(folder);
    if (!directory) {
        return std::nullopt;
    }
    const auto data = storage::read_json_file(*directory / "highlights.json");
    if (data.status == storage::JsonReadStatus::missing) {
        return std::vector<Highlight>{};
    }
    return highlights_from_json(data.document);
}

bool BookStorage::save_highlights(std::string_view folder,
                                  const std::vector<Highlight>& highlights) const {
    const auto directory = book_directory(folder);
    return directory && load_highlights(folder) &&
        storage::write_json_file(*directory / "highlights.json", highlights_to_json(highlights));
}

std::optional<BookInfo> BookStorage::load_book_info(std::string_view folder) const {
    const std::optional<QJsonDocument> document = read_book_document(*this, folder, kBookInfoFile);
    if (!document.has_value()) {
        return std::nullopt;
    }
    return book_info_from_json(*document);
}

bool BookStorage::save_book_info(std::string_view folder, const BookInfo& info) const {
    return write_book_document(*this, folder, kBookInfoFile, book_info_to_json(info));
}

std::optional<std::filesystem::path> BookStorage::epub_path(const BookMetadata& book) const {
    if (!book.epub.has_value()) {
        return std::nullopt;
    }
    const std::optional<std::filesystem::path> directory = book_directory(book.folder);
    if (!directory.has_value()) {
        return std::nullopt;
    }
    return *directory / *book.epub;
}

std::optional<std::filesystem::path> BookStorage::cover_path(const BookMetadata& book) const {
    if (!book.cover.has_value()) {
        return std::nullopt;
    }
    // A cover outside the app directory is stored as an absolute path (a
    // downloaded Google Drive thumbnail).
    if (book.cover->starts_with('/')) {
        return std::filesystem::path(*book.cover);
    }
    return app_directory_ / *book.cover;
}

std::vector<std::string> BookStorage::load_book_order() const {
    const std::optional<QJsonDocument> document = read_document(books_directory_ / kBookOrderFile);
    if (!document.has_value()) {
        return {};
    }
    return book_order_from_json(*document).value_or(std::vector<std::string>{});
}

bool BookStorage::save_book_order(const std::vector<std::string>& order) const {
    return storage::write_json_file(books_directory_ / kBookOrderFile, book_order_to_json(order));
}

std::vector<BookShelf> BookStorage::load_shelves() const {
    const std::optional<QJsonDocument> document = read_document(books_directory_ / kShelvesFile);
    if (!document.has_value()) {
        return {};
    }
    return shelves_from_json(*document).value_or(std::vector<BookShelf>{});
}

bool BookStorage::save_shelves(const std::vector<BookShelf>& shelves) const {
    return storage::write_json_file(books_directory_ / kShelvesFile, shelves_to_json(shelves));
}

LibraryPrefs BookStorage::load_library_prefs() const {
    const auto document = read_document(app_directory_ / kLibraryPrefsFile);
    LibraryPrefs prefs;
    if (document) {
        const auto object = document->object();
        const int option = object.value(kBookshelfSortOption).toInt();
        prefs.sort_option = option >= 0 && option <= 2 ? option : 0;
        prefs.cover_width =
            std::clamp(object.value(kCoverWidth).toInt(prefs.cover_width), 110, 240);
    }
    return prefs;
}

bool BookStorage::save_library_prefs(const LibraryPrefs& prefs) const {
    return storage::write_json_file(
        app_directory_ / kLibraryPrefsFile,
        QJsonDocument(QJsonObject{{kBookshelfSortOption, prefs.sort_option},
                                  {kCoverWidth, prefs.cover_width}}));
}

bool is_cut_off_import(const std::filesystem::path& folder) {
    static const QStringList images{QStringLiteral("jpg"),  QStringLiteral("jpeg"),
                                    QStringLiteral("png"),  QStringLiteral("gif"),
                                    QStringLiteral("webp"), QStringLiteral("svg"),
                                    QStringLiteral("avif"), QStringLiteral("bmp")};
    std::error_code error;
    if (!std::filesystem::is_directory(folder, error)) {
        return false;
    }
    int epubs = 0;
    int covers = 0;
    std::filesystem::directory_iterator iterator(folder, error);
    const std::filesystem::directory_iterator end;
    while (!error && iterator != end) {
        const QString extension =
            json::text(iterator->path().extension().string()).mid(1).toLower();
        std::error_code type_error;
        if (!iterator->is_regular_file(type_error)) {
            return false;
        }
        if (extension == QLatin1StringView("epub")) {
            ++epubs;
        } else if (images.contains(extension)) {
            ++covers;
        } else {
            return false;
        }
        iterator.increment(error);
    }
    return !error && epubs <= 1 && covers <= 1;
}

UnfinishedBook::UnfinishedBook(const BookStorage& library)
    : library_(library), path_(unfinished_folder(library.books_directory())) {
    std::error_code ignored;
    std::filesystem::create_directories(path_, ignored);
}

UnfinishedBook::~UnfinishedBook() {
    remove_folder(path_);
}

const std::filesystem::path& UnfinishedBook::path() const {
    return path_;
}

std::string UnfinishedBook::publish(const BookMetadata& book, const BookInfo& info) const {
    const auto folder = library_.book_directory(book.folder);
    if (!folder) {
        return "The book folder is not inside the books directory";
    }
    if (!storage::write_json_file(path_ / kMetadataFile, book_metadata_to_json(book))) {
        return "Cannot write " + std::string(kMetadataFile);
    }
    if (!storage::write_json_file(path_ / kBookInfoFile, book_info_to_json(info))) {
        return "Cannot write " + std::string(kBookInfoFile);
    }
    const auto kept = library_.deleted_directory(book.folder);
    if (kept && !copy_statistics(*kept, path_)) {
        return "Cannot restore the reading statistics";
    }
    if (is_cut_off_import(*folder)) {
        remove_folder(*folder);
    }
    std::error_code error;
    std::filesystem::rename(path_, *folder, error);
    if (error) {
        return "Cannot create the book folder: " + error.message();
    }
    if (kept) {
        remove_folder(*kept);
    }
    return {};
}

void BookStorage::remove_unfinished_imports() const {
    std::error_code error;
    std::vector<std::filesystem::path> unfinished;
    std::filesystem::directory_iterator iterator(books_directory_, error);
    const std::filesystem::directory_iterator end;
    while (!error && iterator != end) {
        if (iterator->path().filename().string().starts_with(kUnfinishedPrefix)) {
            unfinished.push_back(iterator->path());
        }
        iterator.increment(error);
    }
    std::ranges::for_each(unfinished, remove_folder);
}

ImportResult BookStorage::import_book(std::string_view source_path) const {
    const std::filesystem::path source(source_path);
    std::string error;
    const std::optional<novels::EpubBook> document = novels::EpubBook::open(source, &error);
    if (!document.has_value()) {
        return {{}, error, false};
    }

    const novels::EpubMetadata& metadata = document->metadata();
    const std::string title = metadata.title.empty() ? source.stem().string() : metadata.title;

    std::string folder_name = sanitize_file_name(title);
    if (folder_name.empty()) {
        folder_name = sanitize_file_name(source.stem().string());
    }
    if (folder_name.empty()) {
        return {{}, "Could not derive a book folder name from the title or file name", false};
    }

    const std::optional<std::filesystem::path> folder = book_directory(folder_name);
    if (!folder.has_value()) {
        return {{}, "The book folder is not inside the books directory", false};
    }

    std::error_code filesystem_error;
    if (std::filesystem::exists(*folder, filesystem_error) && !is_cut_off_import(*folder)) {
        return {{}, "", true};
    }

    const UnfinishedBook unfinished(*this);
    const std::filesystem::path epub = unfinished.path() / source.filename();
    std::filesystem::copy_file(source, epub, filesystem_error);
    if (filesystem_error) {
        return {{}, "Cannot copy the EPUB: " + filesystem_error.message(), false};
    }

    // The reader opens the copy, so the copy is what the import validates and
    // what the chapter counts come from.
    const std::optional<reader::BookSession> session = reader::BookSession::open(epub, &error);
    if (!session.has_value()) {
        return {{}, error, false};
    }

    BookMetadata book;
    book.id = QUuid::createUuid().toString(QUuid::WithoutBraces).toUpper().toStdString();
    book.title = title;
    book.epub = source.filename().string();
    book.cover = import_cover(session->book(), unfinished.path(), folder_name);
    book.folder = folder_name;
    book.last_access = reference_now();
    book.book_language = metadata.language;

    if (std::string reason = unfinished.publish(book, session->info()); !reason.empty()) {
        return {{}, std::move(reason), false};
    }
    return {book, "", false};
}

ExportResult BookStorage::export_epub(const BookMetadata& book,
                                      const std::filesystem::path& destination) const {
    const QString target_text = QString::fromStdString(destination.string()).trimmed();
    const QString extension = QString::fromStdString(destination.extension().string());
    if (target_text.isEmpty() ||
        extension.compare(QStringLiteral(".epub"), Qt::CaseInsensitive) != 0) {
        return {ExportOutcome::invalid_extension, "Choose a valid .epub destination."};
    }

    const std::optional<std::filesystem::path> source = epub_path(book);
    std::error_code error;
    if (!source.has_value() || !std::filesystem::is_regular_file(*source, error)) {
        return {ExportOutcome::missing_source, "The private EPUB file no longer exists."};
    }

    // Both sides are made absolute; the comparison is case-insensitive, as on
    // Windows.
    error.clear();
    const std::filesystem::path absolute_source =
        std::filesystem::absolute(*source, error).lexically_normal();
    if (error) {
        return {ExportOutcome::missing_source, "The private EPUB file no longer exists."};
    }
    error.clear();
    const std::filesystem::path absolute_target =
        std::filesystem::absolute(destination, error).lexically_normal();
    if (error) {
        return {ExportOutcome::invalid_extension, "Choose a valid .epub destination."};
    }
    if (QString::fromStdString(absolute_source.string())
            .compare(QString::fromStdString(absolute_target.string()), Qt::CaseInsensitive) == 0) {
        return {ExportOutcome::same_as_source,
                "The export destination must differ from the private EPUB."};
    }

    error.clear();
    const std::filesystem::path directory = absolute_target.parent_path();
    if (directory.empty() || !std::filesystem::is_directory(directory, error)) {
        return {ExportOutcome::missing_directory, "The export folder does not exist."};
    }

    std::ifstream input(*source, std::ios::binary);
    if (!input) {
        return {ExportOutcome::missing_source, "The private EPUB file no longer exists."};
    }
    std::ofstream output(absolute_target, std::ios::binary | std::ios::trunc);
    if (!output) {
        return {ExportOutcome::missing_directory, "The EPUB could not be written to that folder."};
    }
    output << input.rdbuf();
    output.close();
    if (!output) {
        std::filesystem::remove(absolute_target, error);
        return {ExportOutcome::missing_directory, "The EPUB could not be written to that folder."};
    }
    return {ExportOutcome::exported, ""};
}

}  // namespace niratan::books
