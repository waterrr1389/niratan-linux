// SPDX-License-Identifier: GPL-3.0-or-later
//
// One book as the Bookshelf shows it, shared by every view model that lists
// library books so a book reads the same everywhere: id, folder, title (the
// display title), storedTitle, progress (book_progress), percent
// (QString::number(progress * 100, 'f', 1)), finished (progress >= 0.999,
// where ShelfProgressStrip shows its check) and cover (a file URL string,
// empty without a cover).

#pragma once

#include <QVariantMap>

namespace niratan::books {
class BookStorage;
struct LibraryBook;
}  // namespace niratan::books

namespace niratan::viewmodels {

// ShelfProgressStrip shows its finished check from this value up; the
// Currently Reading section ends below it.
inline constexpr double kLibraryBookFinished = 0.999;

QVariantMap library_book_entry(const books::BookStorage& storage, const books::LibraryBook& book);

}  // namespace niratan::viewmodels
