// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Sasayaki audiobook position across lifecycle changes, following
// Features/Sasayaki/SasayakiPlayer.swift: teardown (flush the current time,
// pause and replace the item; it never resets the position to zero) and
// importAudio (teardown then setupPlayer, which seeks the new item to the
// flushed position).
//
// The media is a silent 8 kHz 16-bit mono WAV, which the ffmpeg backend the
// application links reports and seeks headlessly. The Cue fixture from
// tst_reader_sasayaki_navigation.cpp gives the sidecar its book folder.

#include "viewmodels/sasayaki/sasayaki_view_model.h"

#include <QDataStream>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

#include <filesystem>
#include <optional>
#include <string>

#include "../reader/reader_book_fixture.h"
#include "data_root.h"
#include "models/sasayaki/sasayaki.h"
#include "services/books/book_storage.h"
#include "services/storage/app_paths.h"
#include "viewmodels/reader/reader_view_model.h"

using niratan::books::BookStorage;
using niratan::test::book_file_path;
using niratan::test::make_book;
using niratan::test::revision;
using niratan::test::send;
using niratan::test::write_statistics_settings;
using niratan::viewmodels::ReaderViewModel;
using niratan::viewmodels::SasayakiViewModel;

class SasayakiPlaybackTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void init();
    void cleanup();
    void teardown_keeps_the_flushed_position();
    void opening_audio_keeps_the_position();
    void position_saves_report_playback_saved();

   private:
    bool open_book();
    QString write_audio(const QString& name, int seconds);

    niratan::test::TempDataRoot data_root_;
    ReaderViewModel* reader_ = nullptr;
    bool book_open_ = false;
    QTemporaryDir media_;
};

namespace {

// A silent PCM WAV: 8 kHz, 16-bit, one channel, so the ffmpeg backend reports
// a duration and seeks it without any media to decode.
bool write_wav(const QString& path, int seconds) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    const quint32 data_bytes = static_cast<quint32>(seconds) * 16000;
    QByteArray bytes;
    QDataStream out(&bytes, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    out.writeRawData("RIFF", 4);
    out << quint32(36 + data_bytes);
    out.writeRawData("WAVE", 4);
    out.writeRawData("fmt ", 4);
    out << quint32(16) << quint16(1) << quint16(1) << quint32(8000) << quint32(16000) << quint16(2)
        << quint16(16);
    out.writeRawData("data", 4);
    out << data_bytes;
    bytes.append(QByteArray(static_cast<qsizetype>(data_bytes), '\0'));
    return file.write(bytes) == bytes.size();
}

}  // namespace

void SasayakiPlaybackTest::initTestCase() {
    QVERIFY(data_root_.isValid());
    QVERIFY(make_book(QStringLiteral("Cue")));
    QVERIFY(media_.isValid());
    QVERIFY(write_statistics_settings());
    reader_ = ReaderViewModel::instance();
    QVERIFY(open_book());
}

bool SasayakiPlaybackTest::open_book() {
    if (!reader_->openBook(QStringLiteral("Cue")) || revision(*reader_).isEmpty()) {
        return false;
    }
    send(*reader_, "restoreCompleted", {{"token", revision(*reader_)}});
    book_open_ = !reader_->restoring();
    return book_open_;
}

void SasayakiPlaybackTest::init() {
    if (!book_open_) {
        QVERIFY(open_book());
    }
    // Every test starts from an unknown position and no match.
    QFile::remove(book_file_path(QStringLiteral("Cue"), QStringLiteral("sasayaki_playback.json")));
    QFile::remove(book_file_path(QStringLiteral("Cue"), QStringLiteral("sasayaki_match.json")));
}

void SasayakiPlaybackTest::cleanup() {
    if (reader_ != nullptr) {
        reader_->closeBook();
        book_open_ = false;
    }
}

QString SasayakiPlaybackTest::write_audio(const QString& name, int seconds) {
    const QString path = media_.filePath(name);
    return write_wav(path, seconds) ? path : QString();
}

// B3: SasayakiPlayer.teardown flushes the current time and never reports zero,
// so destroying the model keeps the sidecar position.
void SasayakiPlaybackTest::teardown_keeps_the_flushed_position() {
    const QString wav = write_audio(QStringLiteral("clip.wav"), 12);
    QVERIFY(!wav.isEmpty());
    const BookStorage storage(niratan::storage::data_root());
    {
        SasayakiViewModel model;
        QVERIFY(model.openAudio(QUrl::fromLocalFile(wav)));
        QTRY_VERIFY_WITH_TIMEOUT(model.duration() > 0.0, 10000);
        model.seek(5.0);
        QTRY_VERIFY_WITH_TIMEOUT(model.position() > 4.9, 5000);
        auto playback = storage.load_sasayaki_playback("Cue");
        QVERIFY(playback.has_value());
        QCOMPARE(playback->last_position, 5.0);
    }

    auto after = storage.load_sasayaki_playback("Cue");
    QVERIFY(after.has_value());
    QCOMPARE(after->last_position, 5.0);
}

// B4: SasayakiPlayer.importAudio tears the old item down and setupPlayer seeks
// the new one to the flushed position; a pending seek, the stop time and the
// old cue do not carry over.
void SasayakiPlaybackTest::opening_audio_keeps_the_position() {
    const QString wav = write_audio(QStringLiteral("clip.wav"), 12);
    const QString other = write_audio(QStringLiteral("other.wav"), 12);
    QVERIFY(!wav.isEmpty());
    QVERIFY(!other.isEmpty());
    const BookStorage storage(niratan::storage::data_root());

    SasayakiViewModel model;
    QVERIFY(model.openAudio(QUrl::fromLocalFile(wav)));
    QTRY_VERIFY_WITH_TIMEOUT(model.duration() > 0.0, 10000);
    model.seek(5.0);
    QTRY_VERIFY_WITH_TIMEOUT(model.position() > 4.9, 5000);
    auto playback = storage.load_sasayaki_playback("Cue");
    QVERIFY(playback.has_value());
    QCOMPARE(playback->last_position, 5.0);

    QVERIFY(model.openAudio(QUrl::fromLocalFile(other)));
    QCOMPARE(model.position(), 5.0);
    QTRY_COMPARE_WITH_TIMEOUT(model.position(), 5.0, 5000);
    playback = storage.load_sasayaki_playback("Cue");
    QVERIFY(playback.has_value());
    QCOMPARE(playback->last_position, 5.0);
    // A pending seek from the old file would land the new one elsewhere.
    QTest::qWait(1600);
    QCOMPARE(model.position(), 5.0);
}

// SasayakiPlayer calls onPlayback after saving the position (tick, seek,
// flush), not after a rate or delay change.
void SasayakiPlaybackTest::position_saves_report_playback_saved() {
    const QString wav = write_audio(QStringLiteral("clip.wav"), 12);
    QVERIFY(!wav.isEmpty());
    SasayakiViewModel model;
    QSignalSpy saved(&model, &SasayakiViewModel::playbackSaved);
    QVERIFY(model.openAudio(QUrl::fromLocalFile(wav)));
    QTRY_VERIFY_WITH_TIMEOUT(model.duration() > 0.0, 10000);
    saved.clear();
    model.seek(5.0);
    QTRY_VERIFY_WITH_TIMEOUT(model.position() > 4.9, 5000);
    QVERIFY(saved.size() >= 1);
    saved.clear();
    model.setRate(1.5);
    model.setDelay(0.3);
    QCOMPARE(saved.size(), 0);
    model.seek(7.0);
    QTRY_VERIFY_WITH_TIMEOUT(model.position() > 6.9, 5000);
    QVERIFY(saved.size() >= 1);
}

QTEST_MAIN(SasayakiPlaybackTest)
#include "tst_sasayaki_playback.moc"
