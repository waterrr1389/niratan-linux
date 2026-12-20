// SPDX-License-Identifier: GPL-3.0-or-later

#include "services/audio/local_file_server.h"

#include "android_db_fixture.h"

#include <QElapsedTimer>
#include <QHostAddress>
#include <QTcpSocket>
#include <QTest>

#include <sqlite3.h>

#include <array>
#include <optional>
#include <string>

using niratan::audio::LocalFileServer;

// Requests go over a real loopback socket; the android database is built in a
// temporary directory.
namespace {

struct TestDatabase : niratan::test::AndroidDatabase {
    TestDatabase() {
        if (db != nullptr) {
            execute("CREATE TABLE android (source TEXT, file TEXT, data BLOB)");
        }
    }

    void add_audio(std::string_view source, std::string_view file, const QByteArray& data) {
        sqlite3_stmt* statement = nullptr;
        if (sqlite3_prepare_v2(db, "INSERT INTO android VALUES (?, ?, ?)", -1, &statement,
                               nullptr) != SQLITE_OK) {
            return;
        }
        sqlite3_bind_text(statement, 1, source.data(), static_cast<int>(source.size()),
                          SQLITE_TRANSIENT);
        sqlite3_bind_text(statement, 2, file.data(), static_cast<int>(file.size()),
                          SQLITE_TRANSIENT);
        sqlite3_bind_blob(statement, 3, data.constData(), data.size(), SQLITE_TRANSIENT);
        sqlite3_step(statement);
        sqlite3_finalize(statement);
    }
};

struct Response {
    bool complete = false;
    int status = 0;
    QByteArray content_type;
    QByteArray body;
};

Response parse_response(const QByteArray& raw) {
    Response result;
    const int header_end = raw.indexOf("\r\n\r\n");
    if (header_end < 0) {
        return result;
    }
    const QByteArray header = raw.left(header_end);
    const QList<QByteArray> lines = header.split('\n');
    if (lines.isEmpty()) {
        return result;
    }
    const QList<QByteArray> status_parts = lines.front().trimmed().split(' ');
    if (status_parts.size() < 2) {
        return result;
    }
    result.status = status_parts[1].toInt();

    qsizetype length = -1;
    for (const QByteArray& line : lines) {
        const QByteArray trimmed = line.trimmed();
        if (trimmed.startsWith("Content-Type: ")) {
            result.content_type = trimmed.mid(QByteArray("Content-Type: ").size());
        } else if (trimmed.startsWith("Content-Length: ")) {
            length = trimmed.mid(QByteArray("Content-Length: ").size()).toLongLong();
        }
    }
    if (length < 0 || raw.size() < header_end + 4 + length) {
        return result;
    }
    result.body = raw.mid(header_end + 4, length);
    result.complete = true;
    return result;
}

// The client and the server share one event loop, so the request is pumped
// with QTest::qWait instead of a blocking waitForReadyRead.
Response exchange(quint16 port, const QByteArray& target) {
    QTcpSocket socket;
    socket.connectToHost(QHostAddress::LocalHost, port);

    QElapsedTimer timer;
    timer.start();
    while (socket.state() != QAbstractSocket::ConnectedState) {
        if (timer.elapsed() > 2000) {
            return {};
        }
        QTest::qWait(1);
    }
    socket.write("GET " + target + " HTTP/1.1\r\nHost: localhost\r\n\r\n");

    QByteArray raw;
    while (socket.state() != QAbstractSocket::UnconnectedState && timer.elapsed() < 4000) {
        QTest::qWait(2);
        raw += socket.readAll();
    }
    raw += socket.readAll();
    return parse_response(raw);
}

}  // namespace

class LocalFileServerTest : public QObject {
    Q_OBJECT

   private slots:
    void book_images_use_the_active_route();
    void cover_route_serves_the_cover_bytes();
    void sasayaki_route_is_exact();
    void a_blob_is_served_with_its_mime_type();
    void a_blob_decodes_the_file_twice();
    void a_missing_blob_is_not_found();
    void an_audio_path_needs_a_source_and_a_file();
    void json_escapes_quotes_and_control_characters();
};

void LocalFileServerTest::book_images_use_the_active_route() {
    LocalFileServer server({}, 0);
    server.set_book_images("/book-images/current/",
                           [](std::string_view path) -> std::optional<LocalFileServer::BookImage> {
                               if (path == "OEBPS/images/cover #1.png") {
                                   return LocalFileServer::BookImage{"image/png", "image bytes"};
                               }
                               return std::nullopt;
                           });
    QVERIFY(server.is_listening());

    const auto image =
        exchange(server.port(), "/book-images/current/OEBPS/images/cover%20%231.png");
    QVERIFY(image.complete);
    QCOMPARE(image.status, 200);
    QCOMPARE(image.content_type, QByteArray("image/png"));
    QCOMPARE(image.body, QByteArray("image bytes"));
    QCOMPARE(exchange(server.port(), "/book-images/previous/OEBPS/images/cover%20%231.png").status,
             404);
    QCOMPARE(exchange(server.port(), "/book-images/current/OEBPS/content.opf").status, 404);

    server.set_book_images({}, {});
    QVERIFY(!server.is_listening());
}

void LocalFileServerTest::cover_route_serves_the_cover_bytes() {
    LocalFileServer server("", 0);
    server.set_audio_enabled(true);
    QTRY_VERIFY(server.is_listening());

    const Response missing = exchange(server.port(), "/cover/cover.png");
    QVERIFY(missing.complete);
    QCOMPARE(missing.status, 404);

    server.set_cover(QByteArray("PNG"));
    const Response response = exchange(server.port(), "/cover/cover.png");

    QVERIFY(response.complete);
    QCOMPARE(response.status, 200);
    QCOMPARE(response.content_type, QByteArray("application/octet-stream"));
    QCOMPARE(response.body, QByteArray("PNG"));
}

void LocalFileServerTest::sasayaki_route_is_exact() {
    LocalFileServer server("", 0);
    server.set_audio_enabled(true);
    QTRY_VERIFY(server.is_listening());

    QCOMPARE(exchange(server.port(), "/sasayaki/audio.m4a").status, 404);

    server.set_sasayaki_audio(QByteArray("M4A"));
    const Response response = exchange(server.port(), "/sasayaki/audio.m4a?term=x");

    QVERIFY(response.complete);
    QCOMPARE(response.status, 200);
    QCOMPARE(response.content_type, QByteArray("audio/x-m4a"));
    QCOMPARE(response.body, QByteArray("M4A"));
}

void LocalFileServerTest::a_blob_is_served_with_its_mime_type() {
    TestDatabase database;
    QVERIFY(database.db != nullptr);
    database.add_audio("forvo", "cat file.mp3", QByteArray("ID3"));

    LocalFileServer server(database.path, 0);
    server.set_audio_enabled(true);
    QTRY_VERIFY(server.is_listening());

    const Response response = exchange(server.port(), "/localaudio/forvo/cat%20file.mp3");

    QVERIFY(response.complete);
    QCOMPARE(response.status, 200);
    QCOMPARE(response.content_type, QByteArray("audio/mpeg"));
    QCOMPARE(response.body, QByteArray("ID3"));
}

void LocalFileServerTest::a_blob_decodes_the_file_twice() {
    TestDatabase database;
    QVERIFY(database.db != nullptr);
    database.add_audio("forvo", "cat file.mp3", QByteArray("ID3"));

    LocalFileServer server(database.path, 0);
    server.set_audio_enabled(true);
    QTRY_VERIFY(server.is_listening());

    QCOMPARE(exchange(server.port(), "/localaudio/forvo/cat%20file.mp3").status, 200);
    QCOMPARE(exchange(server.port(), "/localaudio/forvo/cat%2520file.mp3").status, 200);
}

void LocalFileServerTest::a_missing_blob_is_not_found() {
    TestDatabase database;
    QVERIFY(database.db != nullptr);

    LocalFileServer server(database.path, 0);
    server.set_audio_enabled(true);
    QTRY_VERIFY(server.is_listening());

    const Response response = exchange(server.port(), "/localaudio/forvo/missing.mp3");

    QVERIFY(response.complete);
    QCOMPARE(response.status, 404);
    QVERIFY(response.body.isEmpty());
}

void LocalFileServerTest::an_audio_path_needs_a_source_and_a_file() {
    TestDatabase database;
    QVERIFY(database.db != nullptr);

    LocalFileServer server(database.path, 0);
    server.set_audio_enabled(true);
    QTRY_VERIFY(server.is_listening());

    QCOMPARE(exchange(server.port(), "/localaudio/forvo").status, 404);
    QCOMPARE(exchange(server.port(), "/localaudio/forvo/").status, 404);
    QCOMPARE(exchange(server.port(), "/localaudio//file.mp3").status, 404);
}

void LocalFileServerTest::json_escapes_quotes_and_control_characters() {
    TestDatabase database;
    QVERIFY(database.db != nullptr);
    database.add_entry("term", "", "a\"b\\c", "x\ny.mp3");

    LocalFileServer server(database.path, 0);
    server.set_audio_enabled(true);
    QTRY_VERIFY(server.is_listening());

    const Response response = exchange(server.port(), "/localaudio/get/?term=term");

    QVERIFY(response.complete);
    QVERIFY(response.body.contains("\"name\":\"a\\\"b\\\\c\""));
    QVERIFY(response.body.contains("x%0Ay.mp3"));
}

QTEST_GUILESS_MAIN(LocalFileServerTest)
#include "tst_local_file_server.moc"
