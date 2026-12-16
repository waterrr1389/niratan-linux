// SPDX-License-Identifier: GPL-3.0-or-later
//
// The bookshelf search and the selected shelf's title, following
// NativeMac/NativeReuseViews.swift displayedSection and shelfTitle.

#include "viewmodels/library/library_view_model.h"
#include "viewmodels/library/library_view_model_state.h"

#include <QLocale>

namespace niratan::viewmodels {

QString LibraryViewModel::search_query() const {
    return search_query_;
}

void LibraryViewModel::setSearchQuery(const QString& query) {
    if (search_query_ == query) {
        return;
    }
    const bool trimmed_changed = search_query_.trimmed() != query.trimmed();
    search_query_ = query;
    emit searchQueryChanged();
    if (trimmed_changed) {
        emit displayedBooksChanged();
    }
}

QString LibraryViewModel::trimmed_search_query() const {
    return search_query_.trimmed();
}

bool LibraryViewModel::search_filtered() const {
    return !trimmed_search_query().isEmpty();
}

QVariantList LibraryViewModel::displayed_books() const {
    if (!search_filtered()) {
        return state_->books_view;
    }
    const QLocale locale;
    const QString query = locale.toLower(trimmed_search_query());
    const auto matches = [&locale, &query](const QVariantMap& book, const QString& key) {
        return locale.toLower(book.value(key).toString()).contains(query);
    };
    QVariantList kept;
    for (const QVariant& entry : state_->books_view) {
        const QVariantMap book = entry.toMap();
        if (matches(book, QStringLiteral("title")) ||
            matches(book, QStringLiteral("storedTitle"))) {
            kept.append(entry);
        }
    }
    return kept;
}

QString LibraryViewModel::selection_title() const {
    const books::LibraryShelfSelection selection = state_->selection();
    switch (selection.shelf) {
        case books::LibraryShelf::all:
            return tr("All Books");
        case books::LibraryShelf::reading:
            return tr("Currently Reading");
        case books::LibraryShelf::unshelved:
            return tr("Unshelved");
        case books::LibraryShelf::shelf:
            return QString::fromStdString(selection.name);
    }
    return tr("All Books");
}

}  // namespace niratan::viewmodels
