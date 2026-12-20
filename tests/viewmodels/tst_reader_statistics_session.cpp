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

#include <filesystem>
#include <optional>
#include <string>

#include "../reader/reader_book_fixture.h"
#include "data_root.h"
#include "services/books/book_storage.h"
#include "services/storage/app_paths.h"

using niratan::books::BookStorage;
using niratan::test::book_file_path;
using niratan::test::make_book;
using niratan::test::revision;
using niratan::test::send;
using niratan::test::wait_for_clock_tick;
using niratan::test::write_statistics_settings;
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
    // Opening another book stores A's bookmark; without this, the next case
    // would open A there and the saved progress report would be a no-op.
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

// NativeReaderView.prepareForReaderLifecycleClose flushes the live session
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

// NativeReaderView.reconcileStatisticsFocus flushes when the statistics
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

// NativeReaderView.persistBookmark reports a failed save instead of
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
