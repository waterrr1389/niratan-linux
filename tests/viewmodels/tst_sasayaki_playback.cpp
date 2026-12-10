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
#include <QUrlQuery>

#include <zip.h>

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

#include "data_root.h"
#include "models/sasayaki/sasayaki.h"
#include "services/books/book_storage.h"
#include "services/storage/app_paths.h"
#include "viewmodels/reader/reader_view_model.h"

using niratan::books::BookStorage;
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

bool make_cue_book() {
    const BookStorage storage(niratan::storage::data_root());
    niratan::books::BookMetadata book;
    book.id = "Cue";
    book.folder = "Cue";
    book.title = "Cue";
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

QString book_file_path(const QString& folder, const QString& file_name) {
    const auto directory =
        BookStorage(niratan::storage::data_root()).book_directory(folder.toStdString());
    return directory ? QString::fromStdString((*directory / file_name.toStdString()).string())
                     : QString();
}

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
    QVERIFY(make_cue_book());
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
