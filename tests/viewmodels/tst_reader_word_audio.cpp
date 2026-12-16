// SPDX-License-Identifier: GPL-3.0-or-later
//
// HoshiNativeMacApp onAppear/onChange and LocalFileServer.swift
// setAudioServer(enabled:) and getAudioSources.

#include "viewmodels/reader/reader_view_model.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTest>
#include <QUrl>

#include <sqlite3.h>

#include <filesystem>
#include <memory>

#include "data_root.h"
#include "services/settings/global_settings.h"
#include "services/storage/app_roots.h"

using niratan::test::TempDataRoot;
using niratan::viewmodels::ReaderViewModel;

namespace {

// The local audio server's source list for the term "test".
QNetworkRequest local_audio_request(int port) {
    return QNetworkRequest(
        QUrl(QStringLiteral("http://127.0.0.1:%1/localaudio/get/?term=test").arg(port)));
}

}  // namespace

class ReaderWordAudioTest : public QObject {
    Q_OBJECT

   private slots:
    void enabling_serves_empty_results_and_disabling_releases_port() {
        TempDataRoot root;
        QVERIFY(root.isValid());
        ReaderViewModel reader(0);
        QVERIFY(!reader.localAudioEnabled());
        QCOMPARE(reader.media_port(), 0);
        reader.setLocalAudioEnabled(true);
        QVERIFY(reader.localAudioEnabled());
        QVERIFY(reader.media_port() != 0);
        QNetworkAccessManager network;
        auto* reply = network.get(local_audio_request(reader.media_port()));
        QTRY_VERIFY(reply->isFinished());
        QCOMPARE(reply->error(), QNetworkReply::NoError);
        QCOMPARE(reply->readAll(), R"({"type":"audioSourceList","audioSources":[]})");
        reader.setLocalAudioEnabled(false);
        QVERIFY(!reader.localAudioEnabled());
        QCOMPARE(reader.media_port(), 0);
    }

    void loads_the_stored_flag_on_construction() {
        TempDataRoot root;
        QVERIFY(root.isValid());
        using namespace niratan::settings;
        QCOMPARE(GlobalSettings::at_data_root().save_enable_local_audio(true), StoreError::none);
        const auto path = niratan::storage::data_root() / "Audio/android.db";
        QVERIFY(std::filesystem::create_directories(path.parent_path()));
        sqlite3* handle = nullptr;
        const int opened = sqlite3_open(path.c_str(), &handle);
        const std::unique_ptr<sqlite3, decltype(&sqlite3_close)> db(handle, &sqlite3_close);
        QCOMPARE(opened, SQLITE_OK);
        QCOMPARE(sqlite3_exec(db.get(),
                              "CREATE TABLE entries(expression, reading, source, file);"
                              "INSERT INTO entries VALUES ('test', 'test', 'Test', 'word.mp3');",
                              nullptr, nullptr, nullptr),
                 SQLITE_OK);
        ReaderViewModel reader(0);
        QVERIFY(reader.localAudioEnabled());
        QVERIFY(reader.media_port() != 0);
        QNetworkAccessManager network;
        auto* reply = network.get(local_audio_request(reader.media_port()));
        QTRY_VERIFY(reply->isFinished());
        QCOMPARE(reply->error(), QNetworkReply::NoError);
        QCOMPARE(
            reply->readAll(),
            QStringLiteral("{\"type\":\"audioSourceList\",\"audioSources\":[{\"name\":\"Test\","
                           "\"url\":\"http://localhost:%1/localaudio/Test/word.mp3\"}]}")
                .arg(reader.media_port())
                .toUtf8());
    }
};

QTEST_GUILESS_MAIN(ReaderWordAudioTest)
#include "tst_reader_word_audio.moc"
