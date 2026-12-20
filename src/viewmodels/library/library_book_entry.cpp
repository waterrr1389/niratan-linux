// SPDX-License-Identifier: GPL-3.0-or-later

#include "viewmodels/library/library_book_entry.h"

#include "models/books/library_model.h"
#include "services/books/book_storage.h"

#include <QString>
#include <QUrl>

namespace niratan::viewmodels {

QVariantMap library_book_entry(const books::BookStorage& storage, const books::LibraryBook& book) {
    const double value = books::book_progress(book);
    QVariantMap entry;
    entry.insert(QStringLiteral("id"), QString::fromStdString(book.metadata.id));
    entry.insert(QStringLiteral("folder"), QString::fromStdString(book.metadata.folder));
    entry.insert(QStringLiteral("title"), QString::fromStdString(book.metadata.display_title()));
    entry.insert(QStringLiteral("storedTitle"), QString::fromStdString(book.metadata.title));
    entry.insert(QStringLiteral("progress"), value);
    entry.insert(QStringLiteral("percent"), QString::number(value * 100.0, 'f', 1));
    entry.insert(QStringLiteral("finished"), value >= kLibraryBookFinished);
    const auto cover = storage.cover_path(book.metadata);
    entry.insert(QStringLiteral("cover"),
                 cover.has_value()
                     ? QUrl::fromLocalFile(QString::fromStdString(cover->string())).toString()
                     : QString());
    return entry;
}

}  // namespace niratan::viewmodels
