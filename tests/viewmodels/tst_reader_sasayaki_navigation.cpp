// SPDX-License-Identifier: GPL-3.0-or-later
//
// The reader half of Sasayaki cue following, following
// NativeMac/NativeReaderView.swift (loadChapterForSasayaki,
// establishProgrammaticDestination, persistBookmark, resetTrackingBaseline,
// nextChapter, previousChapter, jumpToCharacter, jumpToChapter) and
// SasayakiPlayer.pendingCue's readerProgress.
//
// The book "Cue" has two spine chapters of five and three readable characters,
// so a cue offset maps onto a chapter count, a chapter index and the global
// bookmark character. Nothing here loads the web view: the model reports a
// restore and this test answers it, as the page does.

#include "viewmodels/reader/reader_view_model.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTest>

#include <filesystem>
#include <optional>
#include <string>

#include "../reader/reader_book_fixture.h"
#include "data_root.h"
#include "services/books/book_storage.h"
#include "services/storage/app_paths.h"

using niratan::books::BookStorage;
using niratan::test::make_book;
using niratan::test::revision;
using niratan::test::send;
using niratan::test::wait_for_clock_tick;
using niratan::test::write_statistics_settings;
using niratan::viewmodels::ReaderViewModel;

class ReaderSasayakiNavigationTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void cleanup();
    void goToChapterAtWritesTheDestinationBookmark();
    void chapterCharacterCount();
    void readerChapterLoadsStartATransition();
    void goToChapterAtResetsTheStatisticsBaseline();
    void syncBookmarkToProgress();

   private:
    bool open_book();

    niratan::test::TempDataRoot data_root_;
    ReaderViewModel* reader_ = nullptr;
};

namespace {

std::optional<niratan::books::Bookmark> stored_bookmark() {
    return BookStorage(niratan::storage::data_root()).load_bookmark("Cue");
}

}  // namespace

void ReaderSasayakiNavigationTest::initTestCase() {
    QVERIFY(data_root_.isValid());
    QVERIFY(make_book(QStringLiteral("Cue")));
    reader_ = ReaderViewModel::instance();
}

bool ReaderSasayakiNavigationTest::open_book() {
    if (!reader_->openBook("Cue") || revision(*reader_).isEmpty()) {
        return false;
    }
    send(*reader_, "restoreCompleted", {{"token", revision(*reader_)}});
    return !reader_->restoring();
}

void ReaderSasayakiNavigationTest::cleanup() {
    if (reader_ != nullptr) {
        reader_->closeBook();
    }
}

// B5: NativeReaderView.loadChapterForSasayaki and
// establishProgrammaticDestination. The destination bookmark is written before
// the restore and the character count adds the chapter's cue offset to the
// chapters before it.
void ReaderSasayakiNavigationTest::goToChapterAtWritesTheDestinationBookmark() {
    QVERIFY(open_book());
    QVERIFY(!stored_bookmark().has_value());

    reader_->goToChapterAt(1, 0.4);
    QCOMPARE(reader_->chapter_index(), 1);
    auto bookmark = stored_bookmark();
    QVERIFY(bookmark.has_value());
    QCOMPARE(bookmark->chapter_index, 1);
    QCOMPARE(bookmark->progress, 0.4);
    QCOMPARE(bookmark->character_count, 6);

    reader_->goToChapterAt(0, 0.5);
    QCOMPARE(reader_->chapter_index(), 0);
    bookmark = stored_bookmark();
    QVERIFY(bookmark.has_value());
    QCOMPARE(bookmark->chapter_index, 0);
    QCOMPARE(bookmark->progress, 0.5);
    QCOMPARE(bookmark->character_count, 2);

    reader_->goToChapterAt(2, 0.5);
    QCOMPARE(reader_->chapter_index(), 0);
    bookmark = stored_bookmark();
    QVERIFY(bookmark.has_value());
    QCOMPARE(bookmark->chapter_index, 0);
    QCOMPARE(bookmark->progress, 0.5);
    QCOMPARE(bookmark->character_count, 2);
}

// B5: the readable characters of a spine chapter.
void ReaderSasayakiNavigationTest::chapterCharacterCount() {
    QVERIFY(open_book());
    QCOMPARE(reader_->chapterCharacterCount(0), 5);
    QCOMPARE(reader_->chapterCharacterCount(1), 3);
    QCOMPARE(reader_->chapterCharacterCount(2), 0);
    QCOMPARE(reader_->chapterCharacterCount(-1), 0);
}

// B8: nextChapter, previousChapter, jumpToCharacter and jumpToChapter start a
// transition; the Sasayaki chapter load does not repeat it.
void ReaderSasayakiNavigationTest::readerChapterLoadsStartATransition() {
    QVERIFY(open_book());
    QSignalSpy transitions(reader_, &ReaderViewModel::chapterTransitionStarted);
    QVERIFY(transitions.isEmpty());

    reader_->goToChapter(1);
    QCOMPARE(transitions.size(), 1);
    reader_->goToChapter(1);
    QCOMPARE(transitions.size(), 1);

    reader_->goToChapterAt(0, 0.25);
    QCOMPARE(transitions.size(), 1);

    reader_->goToContentsEntry(1, "");
    QCOMPARE(transitions.size(), 2);

    reader_->jumpToCharacter(6);
    QCOMPARE(transitions.size(), 3);

    send(*reader_, "restoreCompleted", {{"token", revision(*reader_)}});
    reader_->goToChapter(0);
    QCOMPARE(transitions.size(), 4);

    send(*reader_, "restoreCompleted", {{"token", revision(*reader_)}});
    reader_->handlePageTurnResult(true, QVariant(QStringLiteral("limit")));
    QCOMPARE(transitions.size(), 5);
    QCOMPARE(reader_->chapter_index(), 1);

    send(*reader_, "restoreCompleted", {{"token", revision(*reader_)}});
    reader_->handlePageTurnResult(false, QVariant(QStringLiteral("limit")));
    QCOMPARE(transitions.size(), 6);
    QCOMPARE(reader_->chapter_index(), 0);
}

// B5: NativeReaderView.establishProgrammaticDestination resets the
// statistics baseline at the destination, so the characters a cue jump
// crosses are not credited (resetTrackingBaseline).
void ReaderSasayakiNavigationTest::goToChapterAtResetsTheStatisticsBaseline() {
    QVERIFY(write_statistics_settings());
    QVERIFY(open_book());
    reader_->setReaderActive(true);
    QVERIFY(reader_->tracking());

    reader_->goToChapterAt(1, 0.4);
    send(*reader_, "restoreCompleted", {{"token", revision(*reader_)}});
    QVERIFY(!reader_->restoring());

    // The first report is the cue destination already: no characters.
    wait_for_clock_tick();
    reader_->updateChapterProgress(0.5);
    QCOMPARE(reader_->statistics_today_characters(), 0);
    // A report past it credits only the two characters read after it.
    wait_for_clock_tick();
    reader_->updateChapterProgress(1.0);
    QCOMPARE(reader_->statistics_today_characters(), 2);
}

// B5: NativeReaderView.syncBookmarkToSasayakiCue's reader side. In the open
// chapter the cue destination is stored without a reload; another chapter
// loads at the cue's progress with its bookmark written first.
void ReaderSasayakiNavigationTest::syncBookmarkToProgress() {
    const auto directory = BookStorage(niratan::storage::data_root()).book_directory("Cue");
    QVERIFY(directory.has_value());
    QFile::remove(QString::fromStdString((*directory / "bookmark.json").string()));
    QVERIFY(open_book());
    QVERIFY(!stored_bookmark().has_value());

    reader_->syncBookmarkToProgress(0, 0.5);
    QCOMPARE(reader_->chapter_index(), 0);
    QCOMPARE(reader_->chapter_progress(), 0.5);
    QVERIFY(!reader_->restoring());
    auto bookmark = stored_bookmark();
    QVERIFY(bookmark.has_value());
    QCOMPARE(bookmark->chapter_index, 0);
    QCOMPARE(bookmark->progress, 0.5);
    QCOMPARE(bookmark->character_count, 2);

    reader_->syncBookmarkToProgress(1, 0.4);
    QCOMPARE(reader_->chapter_index(), 1);
    QCOMPARE(reader_->chapter_progress(), 0.4);
    QVERIFY(reader_->restoring());
    bookmark = stored_bookmark();
    QVERIFY(bookmark.has_value());
    QCOMPARE(bookmark->chapter_index, 1);
    QCOMPARE(bookmark->progress, 0.4);
    QCOMPARE(bookmark->character_count, 6);

    reader_->syncBookmarkToProgress(2, 0.5);
    bookmark = stored_bookmark();
    QVERIFY(bookmark.has_value());
    QCOMPARE(bookmark->chapter_index, 1);
    QCOMPARE(bookmark->progress, 0.4);
    QCOMPARE(bookmark->character_count, 6);
}

QTEST_GUILESS_MAIN(ReaderSasayakiNavigationTest)
#include "tst_reader_sasayaki_navigation.moc"
