// SPDX-License-Identifier: GPL-3.0-or-later
//
// The reader view model tests' book fixture and message helpers.
//
// write_zip writes the given entries, in order, to a new archive, and leaves
// no file behind when an entry cannot be added. write_epub writes the
// two-chapter "Cue" EPUB: one.xhtml holds 一二三四五 and two.xhtml あいう,
// each one paragraph of ideographs or kana only, so every character counts and
// the chapters hold exactly 5 and 3 characters. make_book stores it with its
// metadata under a book folder of the given name, whose id and title are that
// name too. complete_restore reports the shown chapter's restore as the page
// does.

#pragma once

#include "viewmodels/reader/reader_view_model.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QTest>
#include <QUrl>
#include <QUrlQuery>

#include <zip.h>

#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include "services/books/book_storage.h"
#include "services/storage/app_paths.h"

namespace niratan::test {

inline bool write_zip(const std::filesystem::path& path,
                      std::span<const std::pair<const char*, std::string_view>> entries) {
    int error = 0;
    zip_t* archive = zip_open(path.c_str(), ZIP_CREATE | ZIP_TRUNCATE, &error);
    if (archive == nullptr) {
        return false;
    }
    for (const auto& [name, bytes] : entries) {
        auto* source = zip_source_buffer(archive, bytes.data(), bytes.size(), 0);
        if (source == nullptr || zip_file_add(archive, name, source, 0) < 0) {
            if (source != nullptr) {
                zip_source_free(source);
            }
            zip_discard(archive);
            return false;
        }
    }
    if (zip_close(archive) < 0) {
        zip_discard(archive);
        return false;
    }
    return true;
}

inline bool write_epub(const std::filesystem::path& path) {
    const std::string opf = R"XML(<package xmlns="http://www.idpf.org/2007/opf" version="3.0">
    <metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:title>Cue</dc:title></metadata>
    <manifest>
        <item id="one" href="one.xhtml" media-type="application/xhtml+xml"/>
        <item id="two" href="two.xhtml" media-type="application/xhtml+xml"/>
    </manifest>
    <spine>
        <itemref idref="one"/>
        <itemref idref="two"/>
    </spine>
</package>
)XML";
    const std::pair<const char*, std::string_view> entries[]{
        {"mimetype", "application/epub+zip"},
        {"META-INF/container.xml",
         R"XML(<container xmlns="urn:oasis:names:tc:opendocument:xmlns:container" version="1.0">
    <rootfiles>
        <rootfile full-path="book.opf" media-type="application/oebps-package+xml"/>
    </rootfiles>
</container>
)XML"},
        {"book.opf", opf},
        {"one.xhtml", R"XML(<html><body><p>一二三四五</p></body></html>)XML"},
        {"two.xhtml", R"XML(<html><body><p>あいう</p></body></html>)XML"},
    };
    return write_zip(path, entries);
}

inline bool make_book(const QString& folder) {
    const niratan::books::BookStorage storage(niratan::storage::data_root());
    niratan::books::BookMetadata book;
    book.id = folder.toStdString();
    book.folder = folder.toStdString();
    book.title = folder.toStdString();
    book.epub = "book.epub";
    const auto directory = storage.book_directory(book.folder);
    return directory && QDir().mkpath(QString::fromStdString(directory->string())) &&
        write_epub(*directory / "book.epub") && storage.save_metadata(book);
}

inline QString revision(const viewmodels::ReaderViewModel& reader) {
    return QUrlQuery(QUrl(reader.chapter_url())).queryItemValue("v");
}

inline void send(viewmodels::ReaderViewModel& reader, const QString& name,
                 const QJsonObject& data) {
    reader.message(name, QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)));
}

// The page's restoreCompleted report for the chapter now shown.
inline void complete_restore(viewmodels::ReaderViewModel& reader) {
    send(reader, QStringLiteral("restoreCompleted"), {{"token", revision(reader)}});
}

inline bool write_statistics_settings() {
    const auto root = niratan::storage::data_root();
    std::error_code error;
    std::filesystem::create_directories(root, error);
    const QJsonObject settings{
        {"enableStatistics", true},
        {"statisticsAutostartMode", "On"},
        {"statisticsResetTime", 0},
        {"statisticsResetTimeMigratedToMinutes", true},
    };
    QFile file(QString::fromStdString((root / "settings.json").string()));
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
        file.write(QJsonDocument(settings).toJson()) > 0;
}

inline void wait_for_clock_tick() {
    const qint64 start = QDateTime::currentMSecsSinceEpoch();
    while (QDateTime::currentMSecsSinceEpoch() == start) {
        QTest::qWait(1);
    }
}

inline QString book_file_path(const QString& folder, const QString& file_name) {
    const auto directory = niratan::books::BookStorage(niratan::storage::data_root())
                               .book_directory(folder.toStdString());
    return directory ? QString::fromStdString((*directory / file_name.toStdString()).string())
                     : QString();
}

}  // namespace niratan::test
