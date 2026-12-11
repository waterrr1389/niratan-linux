// SPDX-License-Identifier: GPL-3.0-or-later

#include "services/novels/epub_book.h"

#include <QTemporaryDir>
#include <QTest>

#include <zip.h>

#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using niratan::novels::EpubBook;
using niratan::novels::EpubGuideReference;
using niratan::novels::EpubMetadata;
using niratan::novels::EpubSpineItem;
using niratan::novels::EpubTocEntry;

// Core/BookStorage.swift and EPUBKit define what the reader needs; the
// fixture is a minimal container built with the same libzip the parser uses.
namespace {

class ZipWriter {
   public:
    explicit ZipWriter(const std::filesystem::path& path) {
        int error = 0;
        zip_ = zip_open(path.c_str(), ZIP_CREATE | ZIP_TRUNCATE, &error);
    }

    ~ZipWriter() {
        if (zip_ != nullptr) {
            zip_close(zip_);
        }
    }

    ZipWriter(const ZipWriter&) = delete;
    ZipWriter& operator=(const ZipWriter&) = delete;

    bool valid() const { return zip_ != nullptr; }

    // libzip writes the archive on zip_close; open() must see the file.
    void close() {
        if (zip_ != nullptr) {
            zip_close(zip_);
            zip_ = nullptr;
        }
    }

    void add(const std::string& name, std::string data) {
        if (zip_ == nullptr) {
            return;
        }
        storage_.push_back(std::move(data));
        std::string& stored = storage_.back();
        zip_source_t* source =
            zip_source_buffer(zip_, stored.data(), stored.size(), 0);
        if (source == nullptr) {
            return;
        }
        zip_file_add(zip_, name.c_str(), source, ZIP_FL_OVERWRITE);
    }

   private:
    zip_t* zip_ = nullptr;
    std::vector<std::string> storage_;
};

std::string container_xml(const std::string& rootfile) {
    return "<?xml version=\"1.0\"?>"
           "<container version=\"1.0\" "
           "xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\">"
           "<rootfiles><rootfile full-path=\"" +
           rootfile +
           "\" media-type=\"application/oebps-package+xml\"/></rootfiles></container>";
}

std::string nav_xhtml() {
    return "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
           "<html xmlns=\"http://www.w3.org/1999/xhtml\" "
           "xmlns:epub=\"http://www.idpf.org/2007/ops\"><body>"
           "<nav epub:type=\"toc\"><ol>"
           "<li><a href=\"text/chapter1.xhtml\">Chapter One</a></li>"
           "<li><a href=\"text/chapter2.xhtml\">One &amp; Two</a>"
           "<ol><li><a href=\"text/chapter2.xhtml#s1\">Section</a></li></ol></li>"
           "</ol></nav></body></html>";
}

std::string epub3_opf() {
    return "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
           "<package xmlns=\"http://www.idpf.org/2007/opf\" version=\"3.0\" "
           "unique-identifier=\"id\">"
           "<metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\">"
           "<dc:title>Test Book</dc:title><dc:creator>Author Name</dc:creator>"
           "<dc:language>ja</dc:language>"
           "<meta name=\"cover\" content=\"cover-image\"/>"
           "</metadata><manifest>"
           "<item id=\"chapter2\" href=\"text/chapter2.xhtml\" "
           "media-type=\"application/xhtml+xml\"/>"
           "<item id=\"chapter1\" href=\"text/chapter1.xhtml\" "
           "media-type=\"application/xhtml+xml\"/>"
           "<item id=\"nav\" href=\"nav.xhtml\" "
           "media-type=\"application/xhtml+xml\" properties=\"nav\"/>"
           "<item id=\"cover-image\" href=\"images/cover.jpg\" "
           "media-type=\"image/jpeg\" properties=\"cover-image\"/>"
           "</manifest><spine>"
           "<itemref idref=\"chapter1\"/><itemref idref=\"chapter2\"/>"
           "</spine></package>";
}

void write_epub3(ZipWriter& zip) {
    zip.add("mimetype", "application/epub+zip");
    zip.add("META-INF/container.xml", container_xml("OEBPS/content.opf"));
    zip.add("OEBPS/content.opf", epub3_opf());
    zip.add("OEBPS/nav.xhtml", nav_xhtml());
    zip.add("OEBPS/text/chapter1.xhtml", "<html><body>Chapter One body</body></html>");
    zip.add("OEBPS/text/chapter2.xhtml", "<html><body>Chapter Two body</body></html>");
    zip.add("OEBPS/images/cover.jpg", "JPEG");
}

std::string epub2_opf() {
    return "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
           "<package xmlns=\"http://www.idpf.org/2007/opf\" version=\"2.0\" "
           "unique-identifier=\"id\"><metadata "
           "xmlns:dc=\"http://purl.org/dc/elements/1.1/\">"
           "<dc:title>Old Book</dc:title></metadata><manifest>"
           "<item id=\"ncx\" href=\"toc.ncx\" "
           "media-type=\"application/x-dtbncx+xml\"/>"
           "<item id=\"ch\" href=\"ch.xhtml\" "
           "media-type=\"application/xhtml+xml\"/></manifest>"
           "<spine toc=\"ncx\"><itemref idref=\"ch\"/></spine></package>";
}

std::string ncx() {
    return "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
           "<ncx xmlns=\"http://www.daisy.org/z3986/2005/ncx/\" version=\"2005-1\">"
           "<navMap><navPoint id=\"a\"><navLabel><text>Part</text></navLabel>"
           "<content src=\"ch.xhtml\"/>"
           "<navPoint id=\"b\"><navLabel><text>Sub</text></navLabel>"
           "<content src=\"ch.xhtml#x\"/></navPoint></navPoint></navMap></ncx>";
}

std::filesystem::path make_file(const QTemporaryDir& directory, const char* name) {
    return std::filesystem::path(directory.path().toStdString()) / name;
}

// A package at OEBPS/content.opf whose metadata, manifest and spine children
// are given; the opf prefix is declared so opf:role parses.
std::string package_opf(const std::string& metadata, const std::string& manifest,
                        const std::string& spine) {
    return "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
           "<package xmlns=\"http://www.idpf.org/2007/opf\" "
           "xmlns:opf=\"http://www.idpf.org/2007/opf\" version=\"3.0\">"
           "<metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\">"
           "<dc:title>Fixture</dc:title>" +
        metadata + "</metadata><manifest>" +
        "<item id=\"ch\" href=\"text/ch.xhtml\" media-type=\"application/xhtml+xml\"/>" + manifest +
        "</manifest><spine>" + spine + "</spine></package>";
}

std::optional<EpubBook> open_package(const QTemporaryDir& directory, const std::string& opf,
                                     const std::vector<std::pair<std::string, std::string>>& extra,
                                     std::string* error = nullptr) {
    const auto path = make_file(directory, "fixture.epub");
    {
        ZipWriter zip(path);
        if (!zip.valid()) {
            return std::nullopt;
        }
        zip.add("mimetype", "application/epub+zip");
        zip.add("META-INF/container.xml", container_xml("OEBPS/content.opf"));
        zip.add("OEBPS/content.opf", opf);
        zip.add("OEBPS/text/ch.xhtml", "<html><body>Body</body></html>");
        for (const auto& [name, data] : extra) {
            zip.add(name, data);
        }
        zip.close();
    }
    return EpubBook::open(path, error);
}

std::string nav_with_links(const std::string& links) {
    return "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
           "<html xmlns=\"http://www.w3.org/1999/xhtml\" "
           "xmlns:epub=\"http://www.idpf.org/2007/ops\"><body>"
           "<nav epub:type=\"toc\"><ol>" +
        links + "</ol></nav></body></html>";
}

std::optional<std::string> optional_text(bool present, const QString& text) {
    return present ? std::optional<std::string>(text.toStdString()) : std::nullopt;
}

}  // namespace

class EpubBookTest : public QObject {
    Q_OBJECT

   private slots:
    void metadata_and_cover_are_read();
    void the_spine_follows_the_itemref_order();
    void spine_items_keep_linear_and_manifest_inputs();
    void guide_references_are_read_raw();
    void entries_can_be_read_by_href();
    void the_nav_document_supplies_leveled_toc_entries();
    void the_ncx_supplies_the_toc_without_a_nav_document();
    void a_missing_container_or_package_fails();
    void hrefs_are_percent_decoded();
    void the_author_follows_the_creator_role_data();
    void the_author_follows_the_creator_role();
    void svg_cover_images_are_skipped_data();
    void svg_cover_images_are_skipped();
    void svg_spine_items_use_their_xhtml_fallback();
    void nav_titles_are_the_link_text_without_ruby_readings();
    void an_empty_nav_title_reads_unknown();
    void leading_whitespace_before_each_document_is_dropped_data();
    void leading_whitespace_before_each_document_is_dropped();
};

void EpubBookTest::metadata_and_cover_are_read() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ZipWriter zip(make_file(directory, "book.epub"));
    QVERIFY(zip.valid());
    write_epub3(zip);
    zip.close();

    std::string error;
    auto book = EpubBook::open(make_file(directory, "book.epub"), &error);
    QVERIFY2(book.has_value(), error.c_str());

    const std::optional<std::string> expected_author = std::string("Author Name");
    const std::optional<std::string> expected_cover = std::string("OEBPS/images/cover.jpg");
    QCOMPARE(book->metadata().title, std::string("Test Book"));
    QCOMPARE(book->metadata().author, expected_author);
    QCOMPARE(book->metadata().language, std::optional<std::string>{std::string("ja")});
    QCOMPARE(book->metadata().cover_href, expected_cover);
}

void EpubBookTest::the_spine_follows_the_itemref_order() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ZipWriter zip(make_file(directory, "book.epub"));
    QVERIFY(zip.valid());
    write_epub3(zip);
    zip.close();

    auto book = EpubBook::open(make_file(directory, "book.epub"));
    QVERIFY(book.has_value());
    const std::vector<EpubSpineItem> expected{
        EpubSpineItem{"chapter1", "OEBPS/text/chapter1.xhtml", "application/xhtml+xml",
                      "text/chapter1.xhtml", "", true},
        EpubSpineItem{"chapter2", "OEBPS/text/chapter2.xhtml", "application/xhtml+xml",
                      "text/chapter2.xhtml", "", true},
    };
    QCOMPARE(book->spine(), expected);
    QVERIFY(book->guide().empty());
}

void EpubBookTest::spine_items_keep_linear_and_manifest_inputs() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ZipWriter zip(make_file(directory, "book.epub"));
    QVERIFY(zip.valid());
    zip.add("mimetype", "application/epub+zip");
    zip.add("META-INF/container.xml", container_xml("OEBPS/pkg/content.opf"));
    zip.add("OEBPS/pkg/content.opf",
            "<?xml version=\"1.0\"?><package xmlns=\"http://www.idpf.org/2007/opf\" "
            "version=\"3.0\"><metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\">"
            "<dc:title>Linear</dc:title></metadata><manifest>"
            "<item id=\"a\" href=\"text/a.xhtml\" media-type=\"application/xhtml+xml\"/>"
            "<item id=\"b\" href=\"text/b.xhtml\" media-type=\"application/xhtml+xml\"/>"
            "<item id=\"c\" href=\"text/c.xhtml\" media-type=\"application/xhtml+xml\" "
            "properties=\"scripted nav\"/>"
            "<item id=\"d\" href=\"text/d.xhtml\" media-type=\"application/xhtml+xml\"/>"
            "<item id=\"e\" href=\"text/%61.xhtml\" media-type=\"application/xhtml+xml\"/>"
            "</manifest><spine>"
            "<itemref idref=\"a\"/>"
            "<itemref idref=\"b\" linear=\"no\"/>"
            "<itemref idref=\"c\" linear=\"YES\"/>"
            "<itemref idref=\"d\" linear=\"yes\"/>"
            "<itemref idref=\"e\"/>"
            "</spine></package>");
    zip.add("OEBPS/pkg/text/a.xhtml", "<html><body>A</body></html>");
    zip.add("OEBPS/pkg/text/b.xhtml", "<html><body>B</body></html>");
    zip.add("OEBPS/pkg/text/c.xhtml", "<html><body>C</body></html>");
    zip.add("OEBPS/pkg/text/d.xhtml", "<html><body>D</body></html>");
    zip.close();

    auto book = EpubBook::open(make_file(directory, "book.epub"));
    QVERIFY(book.has_value());
    const std::vector<EpubSpineItem> expected{
        EpubSpineItem{"a", "OEBPS/pkg/text/a.xhtml", "application/xhtml+xml", "text/a.xhtml", "",
                      true},
        EpubSpineItem{"b", "OEBPS/pkg/text/b.xhtml", "application/xhtml+xml", "text/b.xhtml", "",
                      false},
        EpubSpineItem{"c", "OEBPS/pkg/text/c.xhtml", "application/xhtml+xml", "text/c.xhtml",
                      "scripted nav", false},
        EpubSpineItem{"d", "OEBPS/pkg/text/d.xhtml", "application/xhtml+xml", "text/d.xhtml", "",
                      true},
        EpubSpineItem{"e", "OEBPS/pkg/text/a.xhtml", "application/xhtml+xml", "text/%61.xhtml", "",
                      true},
    };
    QCOMPARE(book->spine(), expected);
}

void EpubBookTest::guide_references_are_read_raw() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ZipWriter zip(make_file(directory, "book.epub"));
    QVERIFY(zip.valid());
    zip.add("mimetype", "application/epub+zip");
    zip.add("META-INF/container.xml", container_xml("OEBPS/content.opf"));
    zip.add("OEBPS/content.opf",
            "<?xml version=\"1.0\"?><package xmlns=\"http://www.idpf.org/2007/opf\" "
            "version=\"3.0\"><metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\">"
            "<dc:title>Guide</dc:title></metadata><manifest>"
            "<item id=\"c\" href=\"text/c.xhtml\" media-type=\"application/xhtml+xml\"/>"
            "</manifest><spine><itemref idref=\"c\"/></spine><guide>"
            "<reference type=\"toc\" href=\"text/c3.xhtml#part\"/>"
            "<reference type=\"other\" href=\"x\"/>"
            "<reference href=\"no-type\"/>"
            "<reference type=\"notoc\"/>"
            "<reference type=\"toc\" href=\"\"/>"
            "</guide></package>");
    zip.add("OEBPS/text/c.xhtml", "<html><body>Guide body</body></html>");
    zip.close();

    auto book = EpubBook::open(make_file(directory, "book.epub"));
    QVERIFY(book.has_value());
    const std::vector<EpubGuideReference> expected{
        EpubGuideReference{"toc", "text/c3.xhtml#part"},
        EpubGuideReference{"other", "x"},
        EpubGuideReference{"toc", ""},
    };
    QCOMPARE(book->guide(), expected);
}

void EpubBookTest::entries_can_be_read_by_href() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ZipWriter zip(make_file(directory, "book.epub"));
    QVERIFY(zip.valid());
    write_epub3(zip);
    zip.close();

    auto book = EpubBook::open(make_file(directory, "book.epub"));
    QVERIFY(book.has_value());

    const auto chapter = book->read("OEBPS/text/chapter1.xhtml");
    QVERIFY(chapter.has_value());
    QVERIFY(chapter->find("Chapter One body") != std::string::npos);

    const auto cover = book->read("OEBPS/images/cover.jpg");
    QVERIFY(cover.has_value());
    QCOMPARE(*cover, std::string("JPEG"));

    QVERIFY(!book->read("OEBPS/missing.xhtml").has_value());
}

void EpubBookTest::the_nav_document_supplies_leveled_toc_entries() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ZipWriter zip(make_file(directory, "book.epub"));
    QVERIFY(zip.valid());
    write_epub3(zip);
    zip.close();

    auto book = EpubBook::open(make_file(directory, "book.epub"));
    QVERIFY(book.has_value());
    const std::vector<EpubTocEntry> expected{
        EpubTocEntry{0, "Chapter One", "OEBPS/text/chapter1.xhtml"},
        EpubTocEntry{0, "One & Two", "OEBPS/text/chapter2.xhtml"},
        EpubTocEntry{1, "Section", "OEBPS/text/chapter2.xhtml#s1"},
    };
    QCOMPARE(book->toc(), expected);
}

void EpubBookTest::the_ncx_supplies_the_toc_without_a_nav_document() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ZipWriter zip(make_file(directory, "book.epub"));
    QVERIFY(zip.valid());
    zip.add("mimetype", "application/epub+zip");
    zip.add("META-INF/container.xml", container_xml("OEBPS/content.opf"));
    zip.add("OEBPS/content.opf", epub2_opf());
    zip.add("OEBPS/toc.ncx", ncx());
    zip.add("OEBPS/ch.xhtml", "<html><body>Old body</body></html>");
    zip.close();

    auto book = EpubBook::open(make_file(directory, "book.epub"));
    QVERIFY(book.has_value());
    const std::vector<EpubTocEntry> expected{
        EpubTocEntry{0, "Part", "OEBPS/ch.xhtml"},
        EpubTocEntry{1, "Sub", "OEBPS/ch.xhtml#x"},
    };
    QCOMPARE(book->toc(), expected);
}

void EpubBookTest::a_missing_container_or_package_fails() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ZipWriter zip(make_file(directory, "bad.epub"));
    QVERIFY(zip.valid());
    zip.add("mimetype", "application/epub+zip");
    zip.close();

    std::string error;
    const auto book = EpubBook::open(make_file(directory, "bad.epub"), &error);
    QVERIFY(!book.has_value());
    QVERIFY(!error.empty());
}

void EpubBookTest::hrefs_are_percent_decoded() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ZipWriter zip(make_file(directory, "book.epub"));
    QVERIFY(zip.valid());
    zip.add("mimetype", "application/epub+zip");
    zip.add("META-INF/container.xml", container_xml("content.opf"));
    zip.add("content.opf",
            "<?xml version=\"1.0\"?><package xmlns=\"http://www.idpf.org/2007/opf\" "
            "version=\"3.0\"><metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\">"
            "<dc:title>Space</dc:title></metadata><manifest>"
            "<item id=\"c\" href=\"text/chapter%20one.xhtml\" "
            "media-type=\"application/xhtml+xml\"/></manifest>"
            "<spine><itemref idref=\"c\"/></spine></package>");
    zip.add("text/chapter one.xhtml", "<html><body>Spaced</body></html>");
    zip.close();

    auto book = EpubBook::open(make_file(directory, "book.epub"));
    QVERIFY(book.has_value());
    QCOMPARE(book->spine().size(), 1u);
    QCOMPARE(book->spine().front().href, std::string("text/chapter one.xhtml"));
    const auto content = book->read(book->spine().front().href);
    QVERIFY(content.has_value());
    QVERIFY(content->find("Spaced") != std::string::npos);
}

// Hoshi Reader 2d5968f EPUBMetadataParser.parse: the first creator whose
// opf:role, or a <meta property="role" refines="#id">, is aut; else the first.
void EpubBookTest::the_author_follows_the_creator_role_data() {
    QTest::addColumn<QString>("metadata");
    QTest::addColumn<bool>("has_author");
    QTest::addColumn<QString>("author");

    QTest::newRow("B1-illustrator-listed-first-is-skipped")
        << QString("<dc:creator opf:role=\"ill\">Illustrator</dc:creator>"
                   "<dc:creator opf:role=\"aut\">Writer</dc:creator>")
        << true << QString("Writer");
    QTest::newRow("B1-role-must-carry-the-opf-prefix")
        << QString("<dc:creator role=\"aut\">Unprefixed</dc:creator>"
                   "<dc:creator opf:role=\"aut\">Writer</dc:creator>")
        << true << QString("Writer");
    QTest::newRow("B2-refining-meta-after-the-creators")
        << QString("<dc:creator id=\"c1\">Illustrator</dc:creator>"
                   "<dc:creator id=\"c2\">Writer</dc:creator>"
                   "<meta refines=\"#c1\" property=\"role\" scheme=\"marc:relators\">ill</meta>"
                   "<meta refines=\"#c2\" property=\"role\" scheme=\"marc:relators\"> aut </meta>")
        << true << QString("Writer");
    QTest::newRow("B2-refining-meta-before-the-creators")
        << QString("<meta refines=\"#c2\" property=\"role\">aut</meta>"
                   "<dc:creator id=\"c1\">Illustrator</dc:creator>"
                   "<dc:creator id=\"c2\">Writer</dc:creator>")
        << true << QString("Writer");
    QTest::newRow("B2-a-creator-without-id-is-refined-by-a-bare-hash")
        << QString("<dc:creator id=\"c1\">Illustrator</dc:creator>"
                   "<dc:creator>Writer</dc:creator>"
                   "<meta refines=\"#\" property=\"role\">aut</meta>")
        << true << QString("Writer");
    QTest::newRow("B2-meta-without-the-role-property-does-not-count")
        << QString("<dc:creator id=\"c1\">First</dc:creator>"
                   "<dc:creator id=\"c2\">Second</dc:creator>"
                   "<meta refines=\"#c2\" property=\"file-as\">aut</meta>"
                   "<meta refines=\"#c2\" property=\"role\">edt</meta>")
        << true << QString("First");
    QTest::newRow("B3-no-author-match-uses-the-first-creator")
        << QString("<dc:creator opf:role=\"ill\">Illustrator</dc:creator>"
                   "<dc:creator opf:role=\"edt\">Editor</dc:creator>")
        << true << QString("Illustrator");
    QTest::newRow("B3-the-first-of-two-authors-wins")
        << QString("<dc:creator>Plain</dc:creator>"
                   "<dc:creator opf:role=\"aut\">First author</dc:creator>"
                   "<dc:creator opf:role=\"aut\">Second author</dc:creator>")
        << true << QString("First author");
    QTest::newRow("B4-an-empty-first-creator-is-not-replaced")
        << QString("<dc:creator></dc:creator><dc:creator>Later</dc:creator>") << false << QString();
    QTest::newRow("B4-an-empty-author-is-not-replaced")
        << QString("<dc:creator>Illustrator</dc:creator><dc:creator opf:role=\"aut\"/>") << false
        << QString();
}

void EpubBookTest::the_author_follows_the_creator_role() {
    QFETCH(QString, metadata);
    QFETCH(bool, has_author);
    QFETCH(QString, author);

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    std::string error;
    const auto book = open_package(
        directory, package_opf(metadata.toStdString(), "", "<itemref idref=\"ch\"/>"), {}, &error);
    QVERIFY2(book.has_value(), error.c_str());
    QCOMPARE(book->metadata().author, optional_text(has_author, author));
}

// Hoshi Reader ffe77b1 BookshelfViewModel.findCoverInManifest: a cover-image
// item of media type image/svg+xml is skipped; the meta-named item is not.
void EpubBookTest::svg_cover_images_are_skipped_data() {
    QTest::addColumn<QString>("metadata");
    QTest::addColumn<QString>("manifest");
    QTest::addColumn<bool>("has_cover");
    QTest::addColumn<QString>("cover");

    const QString svg_cover("<item id=\"svg\" href=\"images/cover.svg\" "
                            "media-type=\"image/svg+xml\" properties=\"cover-image\"/>");
    const QString raster_cover("<item id=\"jpg\" href=\"images/cover.jpg\" "
                               "media-type=\"image/jpeg\" properties=\"cover-image\"/>");
    QTest::newRow("B5-a-later-raster-cover-image-wins")
        << QString() << svg_cover + raster_cover << true << QString("OEBPS/images/cover.jpg");
    QTest::newRow("B5-the-meta-named-item-is-next")
        << QString("<meta name=\"cover\" content=\"named\"/>")
        << svg_cover + "<item id=\"named\" href=\"images/named.png\" media-type=\"image/png\"/>"
        << true << QString("OEBPS/images/named.png");
    QTest::newRow("B5-the-meta-named-item-may-be-svg")
        << QString("<meta name=\"cover\" content=\"named\"/>")
        << svg_cover + "<item id=\"named\" href=\"images/named.svg\" media-type=\"image/svg+xml\"/>"
        << true << QString("OEBPS/images/named.svg");
}

void EpubBookTest::svg_cover_images_are_skipped() {
    QFETCH(QString, metadata);
    QFETCH(QString, manifest);
    QFETCH(bool, has_cover);
    QFETCH(QString, cover);

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    std::string error;
    const auto book = open_package(
        directory,
        package_opf(metadata.toStdString(), manifest.toStdString(), "<itemref idref=\"ch\"/>"), {},
        &error);
    QVERIFY2(book.has_value(), error.c_str());
    QCOMPARE(book->metadata().cover_href, optional_text(has_cover, cover));
}

// Hoshi Reader ffe77b1 EPUBSpineParser.parse and EPUBManifestParser: a
// non-XHTML item with an XHTML fallback is replaced by it, one level only.
void EpubBookTest::svg_spine_items_use_their_xhtml_fallback() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const std::string manifest =
        "<item id=\"p1\" href=\"img/p1.svg\" media-type=\"image/svg+xml\" fallback=\"x1\"/>"
        "<item id=\"x1\" href=\"text/p1.xhtml\" media-type=\"application/xhtml+xml\" "
        "properties=\"svg\"/>"
        "<item id=\"x2\" href=\"text/p2.xhtml\" media-type=\"application/xhtml+xml\" "
        "fallback=\"x1\"/>"
        "<item id=\"p3\" href=\"img/p3.svg\" media-type=\"image/svg+xml\"/>"
        "<item id=\"p4\" href=\"img/p4.svg\" media-type=\"image/svg+xml\" fallback=\"nowhere\"/>"
        "<item id=\"p5\" href=\"img/p5.svg\" media-type=\"image/svg+xml\" fallback=\"p6\"/>"
        "<item id=\"p6\" href=\"img/p6.svg\" media-type=\"image/svg+xml\" fallback=\"x1\"/>";
    const std::string spine =
        "<itemref idref=\"p1\" linear=\"no\"/><itemref idref=\"x2\"/><itemref idref=\"p3\"/>"
        "<itemref idref=\"p4\"/><itemref idref=\"p5\"/>";
    std::string error;
    const auto book = open_package(directory, package_opf("", manifest, spine), {}, &error);
    QVERIFY2(book.has_value(), error.c_str());

    const std::vector<EpubSpineItem> expected{
        // B6: the fallback's identity and inputs, the itemref's linear.
        EpubSpineItem{"x1", "OEBPS/text/p1.xhtml", "application/xhtml+xml", "text/p1.xhtml", "svg",
                      false},
        // B7: already XHTML, no fallback, a missing fallback, a non-XHTML fallback.
        EpubSpineItem{"x2", "OEBPS/text/p2.xhtml", "application/xhtml+xml", "text/p2.xhtml", "",
                      true},
        EpubSpineItem{"p3", "OEBPS/img/p3.svg", "image/svg+xml", "img/p3.svg", "", true},
        EpubSpineItem{"p4", "OEBPS/img/p4.svg", "image/svg+xml", "img/p4.svg", "", true},
        EpubSpineItem{"p5", "OEBPS/img/p5.svg", "image/svg+xml", "img/p5.svg", "", true},
    };
    QCOMPARE(book->spine(), expected);
}

// Hoshi Reader ffe77b1 EPUBTableOfContentsParser.parseOL and text(of:), in
// document order (task Decision D1).
void EpubBookTest::nav_titles_are_the_link_text_without_ruby_readings() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const std::string links =
        "<li><a href=\"text/c1.xhtml\">\n  <span>第一章</span>\n</a></li>"
        "<li><a href=\"text/c2.xhtml\"><ruby>漢<rp>(</rp><rt>かん</rt><rp>)</rp></ruby>字</a></li>"
        "<li><a href=\"text/c3.xhtml\">第<span>二</span>章</a></li>"
        "<li><a href=\"text/c4.xhtml\">　序章　</a></li>"
        "<li><a href=\"text/c5.xhtml\"> Part <span>One</span>\t</a></li>";
    std::string error;
    const auto book = open_package(
        directory,
        package_opf("",
                    "<item id=\"nav\" href=\"nav.xhtml\" media-type=\"application/xhtml+xml\" "
                    "properties=\"nav\"/>",
                    "<itemref idref=\"ch\"/>"),
        {{"OEBPS/nav.xhtml", nav_with_links(links)}}, &error);
    QVERIFY2(book.has_value(), error.c_str());

    const std::vector<EpubTocEntry> expected{
        EpubTocEntry{0, "第一章", "OEBPS/text/c1.xhtml"},
        EpubTocEntry{0, "漢字", "OEBPS/text/c2.xhtml"},
        EpubTocEntry{0, "第二章", "OEBPS/text/c3.xhtml"},
        EpubTocEntry{0, "序章", "OEBPS/text/c4.xhtml"},
        EpubTocEntry{0, "Part One", "OEBPS/text/c5.xhtml"},
    };
    QCOMPARE(book->toc(), expected);
}

// Hoshi Reader ffe77b1 parseOL: title.isEmpty ? "Unknown" : title.
void EpubBookTest::an_empty_nav_title_reads_unknown() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const std::string links = "<li><a href=\"text/c1.xhtml\"> </a></li>"
                              "<li><a href=\"text/c2.xhtml\"><rt>よみ</rt></a></li>";
    std::string error;
    const auto book = open_package(
        directory,
        package_opf("",
                    "<item id=\"nav\" href=\"nav.xhtml\" media-type=\"application/xhtml+xml\" "
                    "properties=\"nav\"/>",
                    "<itemref idref=\"ch\"/>"),
        {{"OEBPS/nav.xhtml", nav_with_links(links)}}, &error);
    QVERIFY2(book.has_value(), error.c_str());

    const std::vector<EpubTocEntry> expected{
        EpubTocEntry{0, "Unknown", "OEBPS/text/c1.xhtml"},
        EpubTocEntry{0, "Unknown", "OEBPS/text/c2.xhtml"},
    };
    QCOMPARE(book->toc(), expected);
}

// Hoshi Reader 961bcfe AEXMLDocument.init(trimming:): leading tab, LF, CR and
// space bytes are dropped before container.xml, the OPF and the TOC parse.
void EpubBookTest::leading_whitespace_before_each_document_is_dropped_data() {
    QTest::addColumn<QString>("document");
    QTest::newRow("B10-container") << QString("container");
    QTest::newRow("B10-package") << QString("opf");
    QTest::newRow("B10-nav") << QString("nav");
    QTest::newRow("B10-ncx") << QString("ncx");
}

void EpubBookTest::leading_whitespace_before_each_document_is_dropped() {
    QFETCH(QString, document);

    const std::string prefix = "\n \t\r";
    const auto padded = [&](const char* name, std::string data) {
        return document == QLatin1String(name) ? prefix + data : data;
    };
    const bool epub2 = document == QLatin1String("ncx");

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ZipWriter zip(make_file(directory, "book.epub"));
    QVERIFY(zip.valid());
    zip.add("mimetype", "application/epub+zip");
    zip.add("META-INF/container.xml", padded("container", container_xml("OEBPS/content.opf")));
    if (epub2) {
        zip.add("OEBPS/content.opf", epub2_opf());
        zip.add("OEBPS/toc.ncx", padded("ncx", ncx()));
        zip.add("OEBPS/ch.xhtml", "<html><body>Old body</body></html>");
    } else {
        zip.add("OEBPS/content.opf", padded("opf", epub3_opf()));
        zip.add("OEBPS/nav.xhtml", padded("nav", nav_xhtml()));
        zip.add("OEBPS/text/chapter1.xhtml", "<html><body>One</body></html>");
        zip.add("OEBPS/text/chapter2.xhtml", "<html><body>Two</body></html>");
    }
    zip.close();

    std::string error;
    const auto book = EpubBook::open(make_file(directory, "book.epub"), &error);
    QCOMPARE(QString::fromStdString(error), QString());
    QVERIFY(book.has_value());
    QCOMPARE(book->metadata().title, std::string(epub2 ? "Old Book" : "Test Book"));
    QCOMPARE(book->toc().size(), epub2 ? 2u : 3u);
}

QTEST_APPLESS_MAIN(EpubBookTest)
#include "tst_epub_book.moc"
