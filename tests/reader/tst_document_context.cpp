// SPDX-License-Identifier: GPL-3.0-or-later

#include "services/reader/document_context.h"

#include <QTest>

using niratan::books::BookMetadata;
using niratan::books::BookStorage;
using niratan::reader::document_cover_path;
using niratan::reader::document_cover_url;
using niratan::reader::document_title;

class DocumentContextTest : public QObject {
    Q_OBJECT

   private slots:
    void epub_title_takes_precedence();
    void missing_or_empty_epub_title_uses_library_display_title();
    void relative_absolute_and_absent_covers();
    void cover_url_preserves_the_path_extension();
};

// The EPUB title wins over the library titles.
void DocumentContextTest::epub_title_takes_precedence() {
    BookMetadata book;
    book.title = "Original library title";
    book.renamed_title = "Renamed library title";
    QCOMPARE(document_title("本文の題名", book), std::string("本文の題名"));
}

// An explicitly empty dc:title falls back like an absent one.
void DocumentContextTest::missing_or_empty_epub_title_uses_library_display_title() {
    BookMetadata book;
    book.title = "Original library title";
    book.renamed_title = "Renamed library title";
    QCOMPARE(document_title({}, book), std::string("Renamed library title"));
    book.renamed_title.reset();
    QCOMPARE(document_title({}, book), std::string("Original library title"));
}

void DocumentContextTest::relative_absolute_and_absent_covers() {
    const std::filesystem::path app_directory("/app/data");
    const BookStorage storage(app_directory);
    BookMetadata book;
    QVERIFY(!document_cover_path(storage, book).has_value());

    book.cover = "Books/Title/表紙.png";
    const auto relative = document_cover_path(storage, book);
    QVERIFY(relative.has_value());
    QCOMPARE(relative->string(), (app_directory / "Books/Title/表紙.png").string());

    book.cover = "/other/library/表紙.jpg";
    const auto absolute = document_cover_path(storage, book);
    QVERIFY(absolute.has_value());
    QCOMPARE(absolute->string(), std::string("/other/library/表紙.jpg"));
}

void DocumentContextTest::cover_url_preserves_the_path_extension() {
    QVERIFY(document_cover_url({}, 12345).empty());
    QCOMPARE(document_cover_url("/library/cover.scan.JPEG", 12345),
             std::string("http://localhost:12345/cover/cover.JPEG"));
    QCOMPARE(document_cover_url("/library/cover", 12345),
             std::string("http://localhost:12345/cover/cover."));
}

QTEST_APPLESS_MAIN(DocumentContextTest)
#include "tst_document_context.moc"
