// SPDX-License-Identifier: GPL-3.0-or-later
//
// make_sync_book stores the book the reader sync tests open: id "book",
// title "My Book", under `folder`, with a two-chapter EPUB whose first
// chapter is first_characters あ and second second_characters い
// (flows/epub_fixture.h), and book info that counts exactly those
// characters per chapter. False when any step fails.

#pragma once

#include <QDir>
#include <QString>

#include <string>

#include "../flows/epub_fixture.h"
#include "services/books/book_storage.h"
#include "services/storage/app_paths.h"

namespace niratan::test {

inline bool make_sync_book(const QString& folder, int first_characters, int second_characters) {
    const niratan::books::BookStorage storage(niratan::storage::data_root());
    niratan::books::BookMetadata book;
    book.id = "book";
    book.folder = folder.toStdString();
    book.title = "My Book";
    book.epub = "book.epub";
    const auto directory = storage.book_directory(book.folder);
    if (!directory || !QDir().mkpath(QString::fromStdString(directory->string()))) {
        return false;
    }
    std::string first;
    std::string second;
    for (int index = 0; index < first_characters; ++index) {
        first += "あ";
    }
    for (int index = 0; index < second_characters; ++index) {
        second += "い";
    }
    if (!niratan::test::write_epub(*directory / "book.epub", "My Book", first, second)) {
        return false;
    }
    niratan::books::BookInfo info;
    info.character_count = first_characters + second_characters;
    info.chapter_info.emplace("first.xhtml",
                              niratan::books::ChapterInfo{0, 0, first_characters, {}});
    info.chapter_info.emplace(
        "second.xhtml", niratan::books::ChapterInfo{1, first_characters, second_characters, {}});
    return storage.save_metadata(book) && storage.save_book_info(book.folder, info);
}

}  // namespace niratan::test
