// SPDX-License-Identifier: GPL-3.0-or-later
//
// The bookshelf's shelf commands: create, rename and delete a shelf, the shelf
// holding a book, and moving books between shelves. The state and property
// side stays in library_view_model.cpp.

#include "viewmodels/library/library_view_model.h"
#include "viewmodels/library/library_view_model_state.h"

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "models/books/library_model.h"

namespace niratan::viewmodels {
namespace {

using niratan::books::BookShelf;
using niratan::books::LibraryShelf;
using niratan::books::LibraryShelfSelection;
using niratan::books::move_book_to_shelf;
using niratan::books::normalized_shelf_name;
using niratan::books::shelf_name_available;

std::vector<std::string> shelf_names(const std::vector<BookShelf>& shelves) {
    std::vector<std::string> names;
    names.reserve(shelves.size());
    for (const BookShelf& shelf : shelves) {
        names.push_back(shelf.name);
    }
    return names;
}

}  // namespace

QString LibraryViewModel::createShelf(const QString& name) {
    const std::optional<std::string> normalized = normalized_shelf_name(name.toStdString());
    if (!normalized.has_value()) {
        return {};
    }
    if (!shelf_name_available(*normalized, shelf_names(state_->library.shelves))) {
        return {};
    }
    state_->library.shelves.push_back(BookShelf{*normalized, {}});
    if (!state_->storage.save_shelves(state_->library.shelves)) {
        report_error(tr("Could not save the shelves."));
        publish_shelves();
        return QString::fromStdString(*normalized);
    }
    refresh();
    return QString::fromStdString(*normalized);
}

bool LibraryViewModel::renameShelf(const QString& from, const QString& to) {
    const std::string old_name = from.toStdString();
    const auto shelf = std::find_if(
        state_->library.shelves.begin(), state_->library.shelves.end(),
        [&old_name](const BookShelf& candidate) { return candidate.name == old_name; });
    if (shelf == state_->library.shelves.end()) {
        return false;
    }
    const std::optional<std::string> normalized = normalized_shelf_name(to.toStdString());
    if (!normalized.has_value()) {
        return false;
    }
    if (!shelf_name_available(*normalized, shelf_names(state_->library.shelves), old_name)) {
        return false;
    }

    shelf->name = *normalized;
    const bool saved = state_->storage.save_shelves(state_->library.shelves);
    if (!saved) {
        report_error(tr("Could not save the shelves."));
    }
    const std::string old_key =
        selection_text(LibraryShelfSelection{LibraryShelf::shelf, old_name});
    if (state_->selected == old_key) {
        state_->selected = selection_text(LibraryShelfSelection{LibraryShelf::shelf, *normalized});
        emit selectionChanged();
    }
    if (saved) {
        refresh();
    } else {
        publish_shelves();
    }
    return true;
}

void LibraryViewModel::deleteShelf(const QString& name) {
    const std::string target = name.toStdString();
    std::erase_if(state_->library.shelves,
                  [&target](const BookShelf& shelf) { return shelf.name == target; });
    const bool saved = state_->storage.save_shelves(state_->library.shelves);
    if (!saved) {
        report_error(tr("Could not save the shelves."));
    }
    if (state_->selected == selection_text(LibraryShelfSelection{LibraryShelf::shelf, target})) {
        state_->selected = selection_text(LibraryShelfSelection{});
        emit selectionChanged();
    }
    if (saved) {
        refresh();
    } else {
        publish_shelves();
    }
}

QString LibraryViewModel::shelfForBook(const QString& folder) const {
    const auto index = state_->find_book(folder.toStdString());
    if (!index.has_value()) {
        return {};
    }
    const std::string& id = state_->library.books[*index].metadata.id;
    for (const BookShelf& shelf : state_->library.shelves) {
        if (std::ranges::find(shelf.book_ids, id) != shelf.book_ids.end()) {
            return QString::fromStdString(shelf.name);
        }
    }
    return {};
}

void LibraryViewModel::moveBookToShelf(const QString& folder, const QString& shelf) {
    moveBooksToShelf({folder}, shelf);
}

void LibraryViewModel::moveBooksToShelf(const QStringList& folders, const QString& shelf) {
    const std::string target = shelf.toStdString();
    // An empty name is the move menu's "None", which Swift spells as a nil
    // destination: the book leaves every shelf and joins none.
    const std::optional<std::string> destination =
        target.empty() ? std::nullopt : std::optional<std::string>(target);
    for (const QString& folder : folders) {
        const auto index = state_->find_book(folder.toStdString());
        if (!index.has_value()) {
            continue;
        }
        move_book_to_shelf(state_->library.shelves, state_->library.books[*index].metadata.id,
                           destination);
    }
    if (!state_->storage.save_shelves(state_->library.shelves)) {
        report_error(tr("Could not save the shelves."));
        publish_shelves();
        return;
    }
    refresh();
}

}  // namespace niratan::viewmodels
