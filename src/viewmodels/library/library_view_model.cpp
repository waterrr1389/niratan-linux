// SPDX-License-Identifier: GPL-3.0-or-later

#include "library_view_model.h"
#include "library_view_model_state.h"

#include <QFileInfo>
#include <QUrl>
#include <QVariantMap>

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "models/books/library_model.h"
#include "services/books/book_storage.h"
#include "services/storage/app_roots.h"
#include "viewmodels/library/book_import.h"
#include "viewmodels/library/library_book_entry.h"

namespace niratan::viewmodels {
namespace {

using niratan::books::Bookmark;
using niratan::books::BookMetadata;
using niratan::books::BookShelf;
using niratan::books::BookStorage;
using niratan::books::Library;
using niratan::books::LibraryBook;
using niratan::books::LibraryShelf;
using niratan::books::LibraryShelfSelection;
using niratan::books::move_book_to_shelf;
using niratan::books::normalized_order;
using niratan::books::normalized_shelf_name;
using niratan::books::normalized_shelves;
using niratan::books::read_bookmark;
using niratan::books::resolved_selection;
using niratan::books::section_books;
using niratan::books::shelf_name_available;
using niratan::books::SortOption;

// The keys LibraryPage.qml assigns to selectedShelf. Anything else selects the
// whole library, which is also where an unknown shelf lands.
LibraryShelfSelection parse_selection(const std::string& value) {
    if (value == "reading") {
        return LibraryShelfSelection{LibraryShelf::reading, {}};
    }
    if (value == "unshelved") {
        return LibraryShelfSelection{LibraryShelf::unshelved, {}};
    }
    constexpr std::string_view kShelfPrefix = "shelf:";
    if (value.starts_with(kShelfPrefix)) {
        return LibraryShelfSelection{LibraryShelf::shelf, value.substr(kShelfPrefix.size())};
    }
    return LibraryShelfSelection{};
}

SortOption sort_option_of(int option) {
    switch (option) {
        case 1:
            return SortOption::title;
        case 2:
            return SortOption::manual;
        default:
            return SortOption::recent;
    }
}

std::string trim(const std::string& text) {
    return QString::fromStdString(text).trimmed().toStdString();
}

// The local path ends in the "epub" extension, case-insensitively.
bool is_epub_file(const QUrl& url) {
    const QString path = url.toLocalFile();
    return !path.isEmpty() &&
        QFileInfo(path).suffix().compare(QStringLiteral("epub"), Qt::CaseInsensitive) == 0;
}

}  // namespace

LibraryViewModel::State::State() : storage(storage::data_root()) {}

LibraryShelfSelection LibraryViewModel::State::selection() const {
    return parse_selection(selected);
}

SortOption LibraryViewModel::State::sort_option() const {
    return sort_option_of(prefs.sort_option);
}

std::optional<std::size_t> LibraryViewModel::State::find_book(const std::string& folder) const {
    for (std::size_t index = 0; index < library.books.size(); ++index) {
        if (library.books[index].metadata.folder == folder) {
            return index;
        }
    }
    return std::nullopt;
}

// Reads every book with the two sidecars book_progress and read_bookmark
// use, then replaces the stored order and shelves with their normalized
// form. Only a changed value is written back.
void LibraryViewModel::State::load() {
    library.books = storage.load_library_books();

    const std::vector<std::string> ids = books::book_ids(library.books);
    const std::vector<std::string> stored_order = storage.load_book_order();
    library.manual_order = normalized_order(stored_order, ids, ids);
    if (library.manual_order != stored_order && !storage.save_book_order(library.manual_order)) {
        error = LibraryViewModel::tr("Could not save the book order.");
        import_error = false;
    }

    const std::vector<BookShelf> stored_shelves = storage.load_shelves();
    library.shelves = normalized_shelves(stored_shelves, library.books);
    if (library.shelves != stored_shelves && !storage.save_shelves(library.shelves)) {
        error = LibraryViewModel::tr("Could not save the shelves.");
        import_error = false;
    }
}

void LibraryViewModel::State::rebuild_views() {
    books_view.clear();
    const std::vector<LibraryBook> section =
        section_books(library, selection(), sort_option_of(prefs.sort_option));
    for (const LibraryBook& book : section) {
        books_view.append(library_book_entry(storage, book));
    }

    shelves_view.clear();
    for (const BookShelf& shelf : library.shelves) {
        const LibraryShelfSelection shelf_selection{LibraryShelf::shelf, shelf.name};
        shelves_view.append(
            QVariantMap{{QStringLiteral("name"), QString::fromStdString(shelf.name)},
                        {QStringLiteral("count"), books::book_count(library, shelf_selection)}});
    }
}

LibraryViewModel::LibraryViewModel(QObject* parent)
    : QObject(parent), state_(std::make_unique<State>()) {
    state_->prefs = state_->storage.load_library_prefs();
    // The displayed books are the books filtered by the query, so they change
    // with every change of the books.
    connect(this, &LibraryViewModel::booksChanged, this, &LibraryViewModel::displayedBooksChanged);
    const auto& book_import = BookImport::shared();
    connect(&book_import, &BookImport::progressChanged, this,
            &LibraryViewModel::importProgressChanged);
    connect(&book_import, &BookImport::finished, this, [this](bool added) {
        if (added) {
            refresh();
        }
        show_import_results();
    });
    refresh();
    // An import that ended while no page was shown; queued, as the page does
    // not listen yet.
    QMetaObject::invokeMethod(this, &LibraryViewModel::show_import_results, Qt::QueuedConnection);
}

LibraryViewModel::~LibraryViewModel() = default;

QVariantList LibraryViewModel::books() const {
    return state_->books_view;
}

QVariantList LibraryViewModel::shelves() const {
    return state_->shelves_view;
}

QString LibraryViewModel::selected_shelf() const {
    return QString::fromStdString(state_->selected);
}

void LibraryViewModel::setSelectedShelf(const QString& shelf) {
    const std::string resolved =
        selection_text(resolved_selection(state_->library, parse_selection(shelf.toStdString())));
    if (state_->selected == resolved) {
        return;
    }
    state_->selected = resolved;
    state_->rebuild_views();
    emit booksChanged();
    emit selectionChanged();
}

int LibraryViewModel::sort_option() const {
    return state_->prefs.sort_option;
}

void LibraryViewModel::setSortOption(int option) {
    const int clamped = std::clamp(option, 0, 2);
    if (state_->prefs.sort_option == clamped) {
        return;
    }
    state_->prefs.sort_option = clamped;
    if (!state_->storage.save_library_prefs(state_->prefs)) {
        report_error(tr("Could not save the library settings."));
    }
    state_->rebuild_views();
    emit booksChanged();
    emit sortChanged();
}

int LibraryViewModel::cover_width() const {
    return state_->prefs.cover_width;
}

void LibraryViewModel::setCoverWidth(int width) {
    const int clamped = std::clamp(width, 110, 240);
    if (state_->prefs.cover_width == clamped) {
        return;
    }
    state_->prefs.cover_width = clamped;
    if (!state_->storage.save_library_prefs(state_->prefs)) {
        report_error(tr("Could not save the library settings."));
    }
    emit layoutChanged();
}

QString LibraryViewModel::error() const {
    return state_->error;
}

bool LibraryViewModel::isImportError() const {
    return state_->import_error;
}

QString LibraryViewModel::import_progress() const {
    return BookImport::shared().progress();
}

void LibraryViewModel::report_error(const QString& message) {
    state_->error = message;
    state_->import_error = false;
    emit errorChanged();
}

void LibraryViewModel::publish_shelves() {
    state_->rebuild_views();
    emit booksChanged();
    emit shelvesChanged();
}

void LibraryViewModel::clearError() {
    if (state_->error.isEmpty()) {
        return;
    }
    state_->error.clear();
    state_->import_error = false;
    emit errorChanged();
}

QVariantMap LibraryViewModel::smart_counts() const {
    const auto count = [this](LibraryShelf shelf) {
        return books::book_count(state_->library, LibraryShelfSelection{shelf, {}});
    };
    return {{QStringLiteral("all"), count(LibraryShelf::all)},
            {QStringLiteral("reading"), count(LibraryShelf::reading)},
            {QStringLiteral("unshelved"), count(LibraryShelf::unshelved)}};
}

int LibraryViewModel::book_count() const {
    return books::book_count(state_->library, state_->selection());
}

void LibraryViewModel::refresh() {
    const QString previous_error = state_->error;
    state_->load();
    if (state_->error != previous_error) {
        emit errorChanged();
    }

    const std::string resolved =
        selection_text(resolved_selection(state_->library, state_->selection()));
    const bool selection_moved = resolved != state_->selected;
    state_->selected = resolved;

    state_->rebuild_views();
    if (selection_moved) {
        emit selectionChanged();
    }
    emit booksChanged();
    emit shelvesChanged();
}

void LibraryViewModel::importBooks(const QList<QUrl>& files) {
    BookImport::shared().add(files);
}

void LibraryViewModel::cancelImport() {
    BookImport::shared().cancel();
}

void LibraryViewModel::show_import_results() {
    const QStringList duplicates = BookImport::shared().take_duplicates();
    if (!duplicates.isEmpty()) {
        constexpr qsizetype kNamed = 3;
        const QString names = duplicates.first(std::min(duplicates.size(), kNamed)).join(tr(", "));
        emit importSkipped(duplicates.size() <= kNamed
                               ? tr("Already in the library: %1").arg(names)
                               : tr("Already in the library: %1 and %2 more")
                                     .arg(names, QString::number(duplicates.size() - kNamed)));
    }
    const QStringList failures = BookImport::shared().take_failures();
    if (failures.isEmpty()) {
        return;
    }
    state_->error = tr("%1\n\nCheck that the files are readable EPUBs and try again.")
                        .arg(failures.join(u'\n'));
    state_->import_error = true;
    emit errorChanged();
}

bool LibraryViewModel::acceptsDrop(const QList<QUrl>& files) const {
    return std::ranges::any_of(files, is_epub_file);
}

bool LibraryViewModel::importDroppedEPUBs(const QList<QUrl>& files) {
    QList<QUrl> epubs;
    for (const QUrl& file : files) {
        if (is_epub_file(file)) {
            epubs.append(file);
        }
    }
    if (epubs.isEmpty()) {
        return false;
    }
    importBooks(epubs);
    return true;
}

bool LibraryViewModel::canExportBook(const QString& folder) const {
    const auto index = state_->find_book(folder.toStdString());
    if (!index.has_value()) {
        return false;
    }
    return state_->library.books[*index].metadata.epub.has_value();
}

QString LibraryViewModel::exportBaseName(const QString& folder) const {
    const auto index = state_->find_book(folder.toStdString());
    if (!index.has_value()) {
        return {};
    }
    return QString::fromStdString(
        books::export_base_name(state_->library.books[*index].metadata.display_title()));
}

void LibraryViewModel::exportBook(const QString& folder, const QUrl& destination) {
    const auto index = state_->find_book(folder.toStdString());
    if (!index.has_value()) {
        report_error(tr("Book not found."));
        return;
    }
    const books::ExportResult result = state_->storage.export_epub(
        state_->library.books[*index].metadata, destination.toLocalFile().toStdString());
    if (result.outcome != books::ExportOutcome::exported) {
        report_error(QString::fromStdString(result.error));
        return;
    }
    emit bookExported(destination.toLocalFile());
}

void LibraryViewModel::openBook(const QString& folder) {
    if (folder.isEmpty()) {
        return;
    }
    emit bookOpened(folder);
}

void LibraryViewModel::recordBookAccess(const QString& folder) {
    if (folder.isEmpty()) {
        return;
    }
    const std::string folder_name = folder.toStdString();
    auto metadata = state_->storage.load_metadata(folder_name);
    if (!metadata.has_value() || metadata->folder != folder_name) {
        return;
    }
    metadata->last_access = books::reference_now();
    if (!state_->storage.save_metadata(*metadata)) {
        report_error(tr("Could not save the book details."));
    }
    if (const auto index = state_->find_book(folder_name)) {
        state_->library.books[*index].metadata.last_access = metadata->last_access;
        if (sort_option_of(state_->prefs.sort_option) == SortOption::recent) {
            state_->rebuild_views();
            emit booksChanged();
        }
    }
}

void LibraryViewModel::renameBook(const QString& folder, const QString& title) {
    const auto index = state_->find_book(folder.toStdString());
    if (!index.has_value()) {
        return;
    }
    const std::string trimmed = trim(title.toStdString());
    BookMetadata& book = state_->library.books[*index].metadata;
    book.renamed_title = trimmed.empty() ? std::nullopt : std::optional<std::string>(trimmed);
    if (!state_->storage.save_metadata(book)) {
        report_error(tr("Could not save the book details."));
        state_->rebuild_views();
        emit booksChanged();
        return;
    }
    refresh();
}

void LibraryViewModel::deleteBook(const QString& folder) {
    const std::string folder_name = folder.toStdString();
    const auto index = state_->find_book(folder_name);
    if (!index.has_value()) {
        return;
    }
    const std::string id = state_->library.books[*index].metadata.id;
    if (!state_->storage.delete_book(folder_name)) {
        report_error(tr("Could not delete the book."));
        return;
    }
    // A deleted book is off every shelf, and the model helper is what takes an
    // ID out of all of them.
    move_book_to_shelf(state_->library.shelves, id, std::nullopt);
    const bool shelves_saved = state_->storage.save_shelves(state_->library.shelves);
    std::erase(state_->library.manual_order, id);
    const bool order_saved = state_->storage.save_book_order(state_->library.manual_order);
    if (!order_saved) {
        report_error(tr("Could not save the book order."));
    } else if (!shelves_saved) {
        report_error(tr("Could not save the shelves."));
    }
    refresh();
}

bool LibraryViewModel::isLocalBook(const QString& folder) const {
    const auto index = state_->find_book(folder.toStdString());
    return index && !state_->library.books[*index].metadata.external_source_id;
}

QVariantMap LibraryViewModel::miningSource(const QString& folder) const {
    const auto index = state_->find_book(folder.toStdString());
    if (!index) {
        return {};
    }
    const auto& book = state_->library.books[*index].metadata;
    const auto cover = state_->storage.cover_path(book);
    return {
        {QStringLiteral("title"),
         QString::fromStdString(book.title.empty() ? book.display_title() : book.title)},
        {QStringLiteral("coverPath"), cover ? QString::fromStdString(cover->string()) : QString()}};
}

void LibraryViewModel::markRead(const QString& folder) {
    const auto index = state_->find_book(folder.toStdString());
    if (!index.has_value()) {
        return;
    }
    LibraryBook& book = state_->library.books[*index];
    if (book.metadata.external_source_id) {
        return;
    }
    const std::optional<Bookmark> bookmark = read_bookmark(book, books::reference_now());
    if (!bookmark.has_value()) {
        return;
    }
    if (!state_->storage.save_bookmark(book.metadata.folder, *bookmark)) {
        return;
    }
    book.bookmark = bookmark;
    state_->rebuild_views();
    emit booksChanged();
}

}  // namespace niratan::viewmodels
