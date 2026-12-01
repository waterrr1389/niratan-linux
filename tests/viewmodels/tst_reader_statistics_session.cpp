// SPDX-License-Identifier: GPL-3.0-or-later
//
// The reader's statistics session across lifecycle changes, following
// NativeMac/NativeReaderView.swift (prepareForReaderLifecycleClose and
// reconcileStatisticsFocus call flushStats: updateStats then saveStats) and
// NativeMac/ReaderWindowCoordinator.swift (requestOpen: a new session identity
// replaces the open book, after the outgoing view's close path flushed).
//
// Two books "A" and "B" share the Cue fixture's two spine chapters of five and
// three readable characters. Nothing here loads the web view: the model
// reports a restore and this test answers it, as the page does.

#include "viewmodels/reader/reader_view_model.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>
#include <QUrlQuery>

#include <zip.h>

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

#include "data_root.h"
#include "services/books/book_storage.h"
#include "services/storage/app_paths.h"

using niratan::books::BookStorage;
using niratan::viewmodels::ReaderViewModel;

class ReaderStatisticsSessionTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void init();
    void cleanup();
    void opening_another_book_saves_the_statistics_session();
    void leaving_the_reader_saves_the_statistics_session();
    void a_failed_bookmark_write_is_not_edited();

   private:
    bool open_book(const QString& folder);

    niratan::test::TempDataRoot data_root_;
    ReaderViewModel* reader_ = nullptr;
};

namespace {

bool write_epub(const std::filesystem::path& path) {
    int error = 0;
    zip_t* archive = zip_open(path.c_str(), ZIP_CREATE | ZIP_TRUNCATE, &error);
    if (archive == nullptr) {
        return false;
    }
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

bool make_book(const QString& folder) {
    const BookStorage storage(niratan::storage::data_root());
    niratan::books::BookMetadata book;
    book.id = folder.toStdString();
    book.folder = folder.toStdString();
    book.title = folder.toStdString();
    book.epub = "book.epub";
    const auto directory = storage.book_directory(book.folder);
    return directory && QDir().mkpath(QString::fromStdString(directory->string())) &&
        write_epub(*directory / "book.epub") && storage.save_metadata(book);
}

QString revision(const ReaderViewModel& reader) {
    return QUrlQuery(QUrl(reader.chapter_url())).queryItemValue("v");
}

void send(ReaderViewModel& reader, const QString& name, const QJsonObject& data) {
    reader.message(name, QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)));
}

bool write_statistics_settings() {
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

void wait_for_clock_tick() {
    const qint64 start = QDateTime::currentMSecsSinceEpoch();
    while (QDateTime::currentMSecsSinceEpoch() == start) {
        QTest::qWait(1);
    }
}

QString book_file_path(const QString& folder, const QString& file_name) {
    const auto directory =
        BookStorage(niratan::storage::data_root()).book_directory(folder.toStdString());
    return directory ? QString::fromStdString((*directory / file_name.toStdString()).string())
                     : QString();
}

// StatisticsStorage's daily rows: the test reads the first row's credited
// characters, as the TTU file stores them.
int stored_characters(const QString& folder) {
    const QString path = book_file_path(folder, QStringLiteral("statistics.json"));
    QTest::qVerify(QFileInfo::exists(path), "statistics.json exists", qPrintable(path), __FILE__,
                   __LINE__);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return -1;
    }
    const QJsonArray rows = QJsonDocument::fromJson(file.readAll()).array();
    if (rows.isEmpty()) {
        return -1;
    }
    return rows.first().toObject().value(QStringLiteral("charactersRead")).toInt();
}

}  // namespace

void ReaderStatisticsSessionTest::initTestCase() {
    QVERIFY(data_root_.isValid());
    QVERIFY(make_book(QStringLiteral("A")));
    QVERIFY(make_book(QStringLiteral("B")));
    reader_ = ReaderViewModel::instance();
}

bool ReaderStatisticsSessionTest::open_book(const QString& folder) {
    if (!reader_->openBook(folder) || revision(*reader_).isEmpty()) {
        return false;
    }
    send(*reader_, "restoreCompleted", {{"token", revision(*reader_)}});
    return !reader_->restoring();
}

void ReaderStatisticsSessionTest::init() {
    // B1 stores A's bookmark; without this, B2 would open A there and the
    // saved progress report would be a no-op.
    for (const QString& folder : {QStringLiteral("A"), QStringLiteral("B")}) {
        QFile::remove(book_file_path(folder, QStringLiteral("bookmark.json")));
    }
}

void ReaderStatisticsSessionTest::cleanup() {
    if (reader_ != nullptr) {
        reader_->closeBook();
    }
    // Every test starts with an empty session log.
    for (const QString& folder : {QStringLiteral("A"), QStringLiteral("B")}) {
        QFile::remove(book_file_path(folder, QStringLiteral("statistics.json")));
        QFile::remove(book_file_path(folder, QStringLiteral("statistics_sessions.json")));
    }
}

// B1: NativeReaderView.prepareForReaderLifecycleClose flushes the live session
// before ReaderWindowCoordinator.requestOpen replaces the book.
void ReaderStatisticsSessionTest::opening_another_book_saves_the_statistics_session() {
    QVERIFY(write_statistics_settings());
    QVERIFY(open_book(QStringLiteral("A")));
    reader_->setReaderActive(true);
    QVERIFY(reader_->tracking());
    wait_for_clock_tick();
    reader_->updateChapterProgress(0.5);
    QCOMPARE(reader_->statistics_today_characters(), 2);

    QVERIFY(reader_->openBook(QStringLiteral("B")));
    send(*reader_, "restoreCompleted", {{"token", revision(*reader_)}});
    QCOMPARE(stored_characters(QStringLiteral("A")), 2);
}

// B2: NativeReaderView.reconcileStatisticsFocus flushes when the statistics
// context becomes inactive.
void ReaderStatisticsSessionTest::leaving_the_reader_saves_the_statistics_session() {
    QVERIFY(write_statistics_settings());
    QVERIFY(open_book(QStringLiteral("A")));
    reader_->setReaderActive(true);
    QVERIFY(reader_->tracking());
    wait_for_clock_tick();
    reader_->updateChapterProgress(0.5);
    QCOMPARE(reader_->statistics_today_characters(), 2);

    reader_->setReaderActive(false);
    QCOMPARE(stored_characters(QStringLiteral("A")), 2);
}

// B2: NativeReaderView.persistBookmark reports a failed save instead of
// marking the bookmark edited.
void ReaderStatisticsSessionTest::a_failed_bookmark_write_is_not_edited() {
    QVERIFY(open_book(QStringLiteral("A")));

    const QString bookmark = book_file_path(QStringLiteral("A"), QStringLiteral("bookmark.json"));
    QFile damaged(bookmark);
    QVERIFY(damaged.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(damaged.write(QByteArray("not json")), qint64(8));
    damaged.close();

    reader_->updateChapterProgress(0.5);
    QVERIFY(!reader_->bookmark_edited());
    QCOMPARE(reader_->error(), QStringLiteral("Could not save the reading position."));
    QVERIFY(QFile::remove(bookmark));
    reader_->updateChapterProgress(0.6);
    QVERIFY(reader_->bookmark_edited());
    QCOMPARE(reader_->error(), QStringLiteral("Could not save the reading position."));
}

QTEST_GUILESS_MAIN(ReaderStatisticsSessionTest)
#include "tst_reader_statistics_session.moc"
