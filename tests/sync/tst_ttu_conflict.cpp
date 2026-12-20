// SPDX-License-Identifier: GPL-3.0-or-later
// The ttu progress conflict rules of services/sync/ttu_sync.h over a fake
// Drive, as ttu_progress.h and ttu_baseline.h state them (Swift's
// SyncManager.syncBookOnce has no conflict path). What reaches Drive keeps
// SyncManager.exportProgress's progress file; only the date it carries
// follows push_timestamp. The baseline file's format is read and written here
// directly, as ttu_baseline.h states it.

#include "fakes/ttu_fixture.h"
#include "models/sasayaki/sasayaki.h"
#include "services/statistics/statistics_storage.h"
#include "services/sync/ttu_baseline.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>
#include <QTimeZone>

#include <algorithm>
#include <cstdlib>
#include <map>

using namespace niratan;
using namespace niratan::sync;
using namespace ttu_fixture;

namespace {

constexpr auto upload_path = "/upload/drive/v3/files";
// The seeded remote holds 250 of the book's 1000 characters at remote_ms
// (ttu_fixture::progress_json); this device read to 600.
constexpr int local_characters = 600;

std::vector<const FakeDriveServer::Request*> uploads(const FakeDriveServer& server) {
    std::vector<const FakeDriveServer::Request*> out;
    for (const auto& request : server.requests()) {
        if (request.path.startsWith(upload_path)) {
            out.push_back(&request);
        }
    }
    return out;
}

bool requested(const FakeDriveServer& server, const QString& path) {
    return std::ranges::any_of(server.requests(),
                               [&](const auto& request) { return request.path == path; });
}

std::filesystem::path baseline_path(const Library& library) {
    return library.path() / "ttu_sync_baseline.json";
}

bool write_baseline(const Library& library, std::int64_t local, std::int64_t remote) {
    const QJsonObject object{{"localModified", qint64{local}}, {"remoteModified", qint64{remote}}};
    return write(baseline_path(library), QJsonDocument(object).toJson());
}

QByteArray baseline_bytes(const Library& library) {
    QFile file(QString::fromStdString(baseline_path(library).string()));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

std::optional<TtuBaseline> read_baseline(const Library& library) {
    const auto object = QJsonDocument::fromJson(baseline_bytes(library)).object();
    const auto local = object.value("localModified");
    const auto remote = object.value("remoteModified");
    if (!local.isDouble() || !remote.isDouble()) {
        return std::nullopt;
    }
    return TtuBaseline{local.toInteger(), remote.toInteger()};
}

books::Bookmark bookmark_at(int characters, std::int64_t ms) {
    return {1, 0.125, characters, ms / 1000.0 - unix_reference};
}

struct Fixture {
    FakeDriveServer server;
    Library library;
    std::unique_ptr<DriveTransport> transport;
    std::unique_ptr<TtuDrive> drive;
    std::unique_ptr<TtuSync> sync;

    bool start() {
        if (!server.start() || !library.start()) {
            return false;
        }
        server.enable_tree();
        seed_folders(server);
        seed_media(server);
        transport = transport_for(server);
        drive = std::make_unique<TtuDrive>(*transport);
        sync = std::make_unique<TtuSync>(*drive, library.storage, BookDataConverter{}, 0,
                                         QTimeZone::utc());
        return true;
    }

    Result<TtuResult> run(std::optional<SyncDirection> direction, TtuSyncOptions options) {
        Result<TtuResult> result;
        sync->sync_book(library.book, direction, options, result.receive());
        // A sync that never answers fails the caller's result checks.
        static_cast<void>(QTest::qWaitFor([&] { return result.done; }, 5000));
        return result;
    }
};

bool set_modified(const std::filesystem::path& path, std::int64_t ms) {
    QFile file(QString::fromStdString(path.string()));
    return file.open(QIODevice::ReadWrite) &&
        file.setFileTime(QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::utc()),
                         QFileDevice::FileModificationTime);
}

statistics::Statistics day_row(std::string date, std::int64_t stamp, int characters) {
    return {"My Book", std::move(date), characters, 600.0, 7200, 7200, 7200, 7200, stamp};
}

std::map<std::string, int> local_days(const Library& library) {
    std::map<std::string, int> days;
    for (const auto& row : statistics::load_statistics(library.path(), 0, QTimeZone::utc()).daily) {
        days[row.date_key] = row.characters_read;
    }
    return days;
}

// A session whose close was skipped: this device stayed at the baseline
// while Drive moved, and the session left a local-only statistics day and a
// listening position.
bool skipped_session(Fixture& fixture) {
    auto& library = fixture.library;
    return library.bookmark(100, remote_ms - 5000) &&
        write_baseline(library, remote_ms - 5000, remote_ms - 8000) &&
        statistics::import_daily_statistics(
               library.path(), {day_row("2023-07-24", 1690000009000, 77)},
               statistics::StatisticsSyncMode::merge, 0, QTimeZone::utc()) &&
        library.storage.save_sasayaki_playback(library.book.folder, {99.0, 0.0, 1.0F, {}});
}

std::filesystem::path playback_path(const Library& library) {
    return library.path() / "sasayaki_playback.json";
}

TtuSyncOptions options_for(const QString& mode) {
    return {.sync_stats = true,
            .sync_audio_book = true,
            .import_only = mode == "open",
            .push_only = mode == "close"};
}

// The characters per date key in an uploaded statistics document.
std::map<std::string, int> uploaded_characters(const QByteArray& media) {
    std::map<std::string, int> uploaded;
    for (const auto item : QJsonDocument::fromJson(media).array()) {
        const auto object = item.toObject();
        uploaded[object.value("dateKey").toString().toStdString()] =
            object.value("charactersRead").toInt();
    }
    return uploaded;
}

}  // namespace

class TtuConflictTest : public QObject {
    Q_OBJECT

   private slots:
    void baseline_store_round_trips() {
        Library library;
        QVERIFY(library.start());
        QCOMPARE(load_ttu_baseline(library.storage, library.book.folder), std::nullopt);
        QVERIFY(save_ttu_baseline(library.storage, library.book.folder,
                                  {remote_ms + 3, remote_ms - 4}));
        QCOMPARE(read_baseline(library),
                 (std::optional{TtuBaseline{remote_ms + 3, remote_ms - 4}}));
        QCOMPARE(load_ttu_baseline(library.storage, library.book.folder),
                 (std::optional{TtuBaseline{remote_ms + 3, remote_ms - 4}}));
        QVERIFY(write(baseline_path(library), R"({"localModified":1690000000000})"));
        QCOMPARE(load_ttu_baseline(library.storage, library.book.folder), std::nullopt);
        QVERIFY(write(baseline_path(library),
                      R"({"localModified":"1690000000000","remoteModified":1690000000000})"));
        QCOMPARE(load_ttu_baseline(library.storage, library.book.folder), std::nullopt);
        QVERIFY(write(baseline_path(library), "not json"));
        QCOMPARE(load_ttu_baseline(library.storage, library.book.folder), std::nullopt);
        QCOMPARE(load_ttu_baseline(library.storage, "missing"), std::nullopt);
    }

    void conflict_writes_nothing_data() {
        QTest::addColumn<QString>("mode");
        QTest::newRow("bookshelf") << QStringLiteral("bookshelf");
        QTest::newRow("open") << QStringLiteral("open");
        QTest::newRow("close") << QStringLiteral("close");
    }

    // Both sides left the baseline for different positions: the result
    // carries both, and neither Drive nor any local file changes.
    void conflict_writes_nothing() {
        QFETCH(QString, mode);
        Fixture fixture;
        QVERIFY(fixture.start());
        auto& library = fixture.library;
        QVERIFY(library.bookmark(local_characters, remote_ms + 3000));
        QVERIFY(write_baseline(library, remote_ms - 10000, remote_ms - 10000));
        const auto baseline_before = baseline_bytes(library);
        const auto result = fixture.run(std::nullopt, options_for(mode));
        QVERIFY(!result.error);
        QVERIFY(result.value);
        QCOMPARE(result.value->kind, TtuResult::Kind::conflict);
        QCOMPARE(result.value->title, std::string("Display Title"));
        QCOMPARE(result.value->conflict,
                 (std::optional{TtuConflict{0.6, remote_ms + 3000, 0.25, remote_ms}}));
        QVERIFY(uploads(fixture.server).empty());
        // Only the progress file is read to compare positions.
        QVERIFY(requested(fixture.server, "/drive/v3/files/p"));
        QVERIFY(!requested(fixture.server, "/drive/v3/files/s"));
        QVERIFY(!requested(fixture.server, "/drive/v3/files/a"));
        QCOMPARE(library.storage.load_bookmark(library.book.folder),
                 std::optional{bookmark_at(local_characters, remote_ms + 3000)});
        QCOMPARE(baseline_bytes(library), baseline_before);
        QVERIFY(statistics::load_statistics(library.path(), 0, QTimeZone::utc()).daily.empty());
        QCOMPARE(library.storage.load_sasayaki_playback(library.book.folder), std::nullopt);
    }

    // Both sides moved but hold the same characters: synced silently, and the
    // baseline records both dates.
    void both_moved_to_the_same_position_syncs() {
        Fixture fixture;
        QVERIFY(fixture.start());
        auto& library = fixture.library;
        QVERIFY(library.bookmark(251, remote_ms + 3000));
        QVERIFY(write_baseline(library, remote_ms - 10000, remote_ms - 10000));
        const auto result = fixture.run(std::nullopt, options_for("bookshelf"));
        QVERIFY(!result.error);
        QVERIFY(result.value);
        QCOMPARE(result.value->kind, TtuResult::Kind::synced);
        QCOMPARE(result.value->conflict, std::nullopt);
        QVERIFY(uploads(fixture.server).empty());
        QCOMPARE(library.storage.load_bookmark(library.book.folder),
                 std::optional{bookmark_at(251, remote_ms + 3000)});
        QCOMPARE(read_baseline(library), (std::optional{TtuBaseline{remote_ms + 3000, remote_ms}}));
    }

    // Keep this device: a forced export whose local date is older than the
    // remote one is stamped one millisecond past the remote, on Drive and in
    // the saved bookmark, and becomes the baseline.
    void keep_this_device_stamps_past_the_remote() {
        Fixture fixture;
        QVERIFY(fixture.start());
        auto& library = fixture.library;
        QVERIFY(library.bookmark(local_characters, remote_ms - 4000));
        QVERIFY(write_baseline(library, remote_ms - 10000, remote_ms - 10000));
        const auto conflict = fixture.run(std::nullopt, options_for("bookshelf"));
        QVERIFY(conflict.value);
        QCOMPARE(conflict.value->kind, TtuResult::Kind::conflict);
        const auto result = fixture.run(SyncDirection::export_to_ttu, options_for("bookshelf"));
        QVERIFY(!result.error);
        QCOMPARE(result.value,
                 (std::optional{TtuResult{TtuResult::Kind::exported, "Display Title", 600}}));
        const auto writes = uploads(fixture.server);
        const auto progress = std::ranges::find_if(writes, [](const auto* request) {
            return request->path == QStringLiteral("/upload/drive/v3/files/p");
        });
        QVERIFY(progress != writes.end());
        QCOMPARE((*progress)->method, "PATCH");
        QCOMPARE((*progress)->metadata.value("name").toString(),
                 QStringLiteral("progress_1_6_1690000000001_0.6.json"));
        QCOMPARE(
            QJsonDocument::fromJson((*progress)->media),
            QJsonDocument::fromJson(
                R"({"dataId":7,"exploredCharCount":600,"progress":0.6,"lastBookmarkModified":1690000000001})"));
        QCOMPARE(library.storage.load_bookmark(library.book.folder),
                 std::optional{bookmark_at(local_characters, remote_ms + 1)});
        QCOMPARE(read_baseline(library),
                 (std::optional{TtuBaseline{remote_ms + 1, remote_ms + 1}}));
    }

    // Use the other device: a forced import takes the remote position and
    // records it as the baseline.
    void use_other_device_imports_and_records_the_baseline() {
        Fixture fixture;
        QVERIFY(fixture.start());
        auto& library = fixture.library;
        QVERIFY(library.bookmark(local_characters, remote_ms + 3000));
        QVERIFY(write_baseline(library, remote_ms - 10000, remote_ms - 10000));
        const auto result = fixture.run(SyncDirection::import_from_ttu, options_for("bookshelf"));
        QVERIFY(!result.error);
        QCOMPARE(result.value,
                 (std::optional{TtuResult{TtuResult::Kind::imported, "Display Title", 250}}));
        const auto saved = library.storage.load_bookmark(library.book.folder);
        QCOMPARE(
            saved,
            (std::optional{books::Bookmark{1, 0.0625, 250, remote_ms / 1000.0 - unix_reference}}));
        QVERIFY(uploads(fixture.server).empty());
        const auto stored_ms = bookmark_milliseconds(*saved);
        QVERIFY(stored_ms);
        QCOMPARE(read_baseline(library), (std::optional{TtuBaseline{*stored_ms, remote_ms}}));
    }

    void baseline_follows_each_outcome_data() {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<bool>("seed");
        QTest::addColumn<qint64>("base_local");
        QTest::addColumn<qint64>("base_remote");
        QTest::addColumn<qint64>("local_ms");
        QTest::addColumn<int>("kind");
        // The expected baseline: "none", "unchanged", "pushed" (both halves at
        // local_ms), "pulled" (the saved bookmark and remote_ms) or "dates"
        // (local_ms and remote_ms).
        QTest::addColumn<QString>("expected");
        using Kind = TtuResult::Kind;
        const auto row = [](const char* name, const char* mode, bool seed, qint64 local,
                            qint64 remote, qint64 at, Kind kind, const char* expected) {
            QTest::newRow(name) << QString::fromLatin1(mode) << seed << local << remote << at
                                << int(kind) << QString::fromLatin1(expected);
        };
        const qint64 r = remote_ms;
        row("first sync imports", "bookshelf", false, 0, 0, r - 1000, Kind::imported, "pulled");
        row("first sync exports", "bookshelf", false, 0, 0, r + 2000, Kind::exported, "pushed");
        row("first sync synced", "bookshelf", false, 0, 0, r, Kind::synced, "dates");
        row("push", "bookshelf", true, r, r, r + 2000, Kind::exported, "pushed");
        row("pull", "bookshelf", true, r - 5000, r - 8000, r - 5000, Kind::imported, "pulled");
        row("synced", "bookshelf", true, r - 5000, r, r - 5000, Kind::synced, "dates");
        row("open pull", "open", true, r - 5000, r - 8000, r - 5000, Kind::imported, "pulled");
        row("open skips a push", "open", true, r, r, r + 2000, Kind::skipped, "unchanged");
        row("open first sync skips a push", "open", false, 0, 0, r + 2000, Kind::skipped, "none");
        row("close first sync skips a pull", "close", false, 0, 0, r - 1000, Kind::skipped, "none");
        row("failure", "fail", true, r, r, r + 2000, Kind::skipped, "unchanged");
    }

    void baseline_follows_each_outcome() {
        QFETCH(QString, mode);
        QFETCH(bool, seed);
        QFETCH(qint64, base_local);
        QFETCH(qint64, base_remote);
        QFETCH(qint64, local_ms);
        QFETCH(int, kind);
        QFETCH(QString, expected);
        Fixture fixture;
        QVERIFY(fixture.start());
        auto& library = fixture.library;
        QVERIFY(library.bookmark(local_characters, local_ms));
        if (seed) {
            QVERIFY(write_baseline(library, base_local, base_remote));
        }
        const auto before = baseline_bytes(library);
        if (mode == "fail") {
            fixture.server.enqueue({500, {}});
        }
        const auto result = fixture.run(std::nullopt, options_for(mode));
        if (mode == "fail") {
            QVERIFY(result.error);
        } else {
            QVERIFY(!result.error);
            QVERIFY(result.value);
            QCOMPARE(int(result.value->kind), kind);
        }
        if (expected == "none") {
            QVERIFY(!std::filesystem::exists(baseline_path(library)));
        } else if (expected == "unchanged") {
            QCOMPARE(baseline_bytes(library), before);
        } else if (expected == "pushed") {
            QCOMPARE(read_baseline(library), (std::optional{TtuBaseline{local_ms, local_ms}}));
        } else if (expected == "dates") {
            QCOMPARE(read_baseline(library), (std::optional{TtuBaseline{local_ms, remote_ms}}));
        } else {
            const auto saved = library.storage.load_bookmark(library.book.folder);
            QVERIFY(saved);
            QCOMPARE(saved->character_count, 250);
            const auto stored_ms = bookmark_milliseconds(*saved);
            QVERIFY(stored_ms);
            QCOMPARE(read_baseline(library), (std::optional{TtuBaseline{*stored_ms, remote_ms}}));
        }
    }

    // The reader close never pulls: Drive moved while this device stayed at
    // the baseline, so nothing is read, uploaded or saved.
    void close_does_nothing_when_only_drive_moved() {
        Fixture fixture;
        QVERIFY(fixture.start());
        auto& library = fixture.library;
        QVERIFY(library.bookmark(100, remote_ms - 5000));
        QVERIFY(write_baseline(library, remote_ms - 5000, remote_ms - 8000));
        const auto before = baseline_bytes(library);
        const auto result = fixture.run(std::nullopt, options_for("close"));
        QVERIFY(!result.error);
        QVERIFY(result.value);
        QCOMPARE(result.value->kind, TtuResult::Kind::skipped);
        QVERIFY(uploads(fixture.server).empty());
        QVERIFY(!requested(fixture.server, "/drive/v3/files/p"));
        QCOMPARE(library.storage.load_bookmark(library.book.folder),
                 std::optional{bookmark_at(100, remote_ms - 5000)});
        QCOMPARE(baseline_bytes(library), before);
        QVERIFY(statistics::load_statistics(library.path(), 0, QTimeZone::utc()).daily.empty());
        QCOMPARE(library.storage.load_sasayaki_playback(library.book.folder), std::nullopt);
    }

    // A close after reading with Drive untouched uploads, and the upload
    // becomes the baseline.
    void close_uploads_when_only_local_moved() {
        Fixture fixture;
        QVERIFY(fixture.start());
        auto& library = fixture.library;
        QVERIFY(library.bookmark(local_characters, remote_ms + 2000));
        QVERIFY(write_baseline(library, remote_ms, remote_ms));
        const auto result = fixture.run(std::nullopt, options_for("close"));
        QVERIFY(!result.error);
        QCOMPARE(result.value,
                 (std::optional{TtuResult{TtuResult::Kind::exported, "Display Title", 600}}));
        const auto writes = uploads(fixture.server);
        QVERIFY(std::ranges::any_of(writes, [](const auto* request) {
            return request->metadata.value("name").toString() ==
                QStringLiteral("progress_1_6_1690000002000_0.6.json");
        }));
        QCOMPARE(read_baseline(library),
                 (std::optional{TtuBaseline{remote_ms + 2000, remote_ms + 2000}}));
    }

    // A pull the decision chose takes Drive's audiobook position only when
    // Drive's file is newer than the local playback file, so a listening
    // position from a session whose close was skipped survives the next open.
    void chosen_pull_keeps_a_newer_local_audiobook_position_data() {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<bool>("local_newer");
        for (const auto* mode : {"open", "bookshelf"}) {
            QTest::addRow("%s, local newer", mode) << QString::fromLatin1(mode) << true;
            QTest::addRow("%s, Drive newer", mode) << QString::fromLatin1(mode) << false;
        }
    }

    void chosen_pull_keeps_a_newer_local_audiobook_position() {
        QFETCH(QString, mode);
        QFETCH(bool, local_newer);
        Fixture fixture;
        QVERIFY(fixture.start());
        auto& library = fixture.library;
        QVERIFY(skipped_session(fixture));
        // Drive's audioBook file is stamped 1690000001000 (ttu_fixture).
        QVERIFY(set_modified(playback_path(library),
                             local_newer ? remote_ms + 5000 : remote_ms - 5000));
        const auto closed = fixture.run(std::nullopt, options_for("close"));
        QVERIFY(closed.value);
        QCOMPARE(closed.value->kind, TtuResult::Kind::skipped);
        const auto result = fixture.run(std::nullopt, options_for(mode));
        QVERIFY(!result.error);
        QVERIFY(result.value);
        QCOMPARE(result.value->kind, TtuResult::Kind::imported);
        QCOMPARE(library.storage.load_bookmark(library.book.folder)->character_count, 250);
        const auto playback = library.storage.load_sasayaki_playback(library.book.folder);
        QVERIFY(playback);
        QCOMPARE(playback->last_position, local_newer ? 99.0 : 42.5);
    }

    // In Replace mode a pull the decision chose merges statistics, so a local
    // day from a session whose close was skipped survives the next open and
    // reaches Drive with the next upload.
    void chosen_pull_merges_statistics_in_replace_mode() {
        Fixture fixture;
        QVERIFY(fixture.start());
        auto& library = fixture.library;
        QVERIFY(skipped_session(fixture));
        auto options = options_for("close");
        options.stats_mode = statistics::StatisticsSyncMode::replace;
        const auto closed = fixture.run(std::nullopt, options);
        QVERIFY(closed.value);
        QCOMPARE(closed.value->kind, TtuResult::Kind::skipped);

        options = options_for("open");
        options.stats_mode = statistics::StatisticsSyncMode::replace;
        const auto opened = fixture.run(std::nullopt, options);
        QVERIFY(!opened.error);
        QVERIFY(opened.value);
        QCOMPARE(opened.value->kind, TtuResult::Kind::imported);
        QCOMPARE(local_days(library),
                 (std::map<std::string, int>{{"2023-07-22", 1200}, {"2023-07-24", 77}}));

        // This device reads on; the next upload carries the day.
        QVERIFY(library.bookmark(local_characters, remote_ms + 60000));
        options = options_for("bookshelf");
        options.stats_mode = statistics::StatisticsSyncMode::replace;
        const auto pushed = fixture.run(std::nullopt, options);
        QVERIFY(!pushed.error);
        QVERIFY(pushed.value);
        QCOMPARE(pushed.value->kind, TtuResult::Kind::exported);
        const auto& requests = fixture.server.requests();
        const auto stats = std::ranges::find_if(requests, [](const auto& request) {
            return request.method == "PATCH" &&
                request.path == QStringLiteral("/upload/drive/v3/files/s");
        });
        QVERIFY(stats != requests.end());
        const std::map<std::string, int> uploaded = uploaded_characters(stats->media);
        QCOMPARE(uploaded.count("2023-07-24"), 1U);
        QCOMPARE(uploaded.at("2023-07-24"), 77);
    }

    // A forced Import (the manual entry and "use the other device") still
    // takes Drive's side: the audiobook position even when the local file is
    // newer, and Replace statistics.
    void forced_import_replaces_audiobook_and_statistics() {
        Fixture fixture;
        QVERIFY(fixture.start());
        auto& library = fixture.library;
        QVERIFY(skipped_session(fixture));
        QVERIFY(set_modified(playback_path(library), remote_ms + 5000));
        auto options = options_for("bookshelf");
        options.stats_mode = statistics::StatisticsSyncMode::replace;
        const auto result = fixture.run(SyncDirection::import_from_ttu, options);
        QVERIFY(!result.error);
        QVERIFY(result.value);
        QCOMPARE(result.value->kind, TtuResult::Kind::imported);
        const auto playback = library.storage.load_sasayaki_playback(library.book.folder);
        QVERIFY(playback);
        QCOMPARE(playback->last_position, 42.5);
        QCOMPARE(local_days(library), (std::map<std::string, int>{{"2023-07-22", 1200}}));
    }

    // An upload (the close or one while reading) where neither side's
    // progress moved still sends the statistics and, when the local playback
    // file is newer than Drive's audioBook file, the audiobook position. The
    // progress file and the bookmark stay as they are, and the baseline keeps
    // the dates both sides still hold.
    void unmoved_upload_sends_statistics_and_a_newer_audiobook_data() {
        QTest::addColumn<bool>("local_audio_newer");
        QTest::newRow("local audio newer") << true;
        QTest::newRow("Drive audio newer") << false;
    }

    void unmoved_upload_sends_statistics_and_a_newer_audiobook() {
        QFETCH(bool, local_audio_newer);
        Fixture fixture;
        QVERIFY(fixture.start());
        auto& library = fixture.library;
        QVERIFY(skipped_session(fixture));
        QVERIFY(write_baseline(library, remote_ms - 5000, remote_ms));
        // Drive's audioBook file is stamped 1690000001000 (ttu_fixture).
        QVERIFY(set_modified(playback_path(library),
                             local_audio_newer ? remote_ms + 5000 : remote_ms - 5000));
        const auto result = fixture.run(std::nullopt, options_for("close"));
        QVERIFY(!result.error);
        QVERIFY(result.value);
        QCOMPARE(result.value->kind, TtuResult::Kind::synced);

        const auto& requests = fixture.server.requests();
        const auto write_to = [&](const QString& path) {
            return std::ranges::find_if(requests, [&](const auto& request) {
                return request.method == "PATCH" && request.path == path;
            });
        };
        QVERIFY(write_to(QStringLiteral("/upload/drive/v3/files/p")) == requests.end());
        const auto stats = write_to(QStringLiteral("/upload/drive/v3/files/s"));
        QVERIFY(stats != requests.end());
        const std::map<std::string, int> uploaded = uploaded_characters(stats->media);
        QCOMPARE(uploaded, (std::map<std::string, int>{{"2023-07-22", 1200}, {"2023-07-24", 77}}));
        const auto audio = write_to(QStringLiteral("/upload/drive/v3/files/a"));
        if (local_audio_newer) {
            QVERIFY(audio != requests.end());
            QCOMPARE(QJsonDocument::fromJson(audio->media).object().value("playbackPosition"),
                     QJsonValue(99.0));
        } else {
            QVERIFY(audio == requests.end());
        }
        QCOMPARE(library.storage.load_bookmark(library.book.folder),
                 std::optional{bookmark_at(100, remote_ms - 5000)});
        QCOMPARE(read_baseline(library), (std::optional{TtuBaseline{remote_ms - 5000, remote_ms}}));
    }

    void push_keeps_a_page_saved_during_the_upload_data() {
        QTest::addColumn<QString>("mode");
        QTest::addColumn<bool>("forced");
        QTest::newRow("bookshelf") << QStringLiteral("bookshelf") << false;
        QTest::newRow("close") << QStringLiteral("close") << false;
        QTest::newRow("keep this device") << QStringLiteral("bookshelf") << true;
    }

    // A page the reader saves while the progress upload waits on Drive
    // survives on disk, and the next sync pushes it with no conflict: the
    // baseline pairs the uploaded date with Drive's new one.
    void push_keeps_a_page_saved_during_the_upload() {
        QFETCH(QString, mode);
        QFETCH(bool, forced);
        Fixture fixture;
        QVERIFY(fixture.start());
        auto& library = fixture.library;
        QVERIFY(library.bookmark(local_characters, remote_ms + 2000));
        QVERIFY(write_baseline(library, remote_ms, remote_ms));
        fixture.server.hold_next(QStringLiteral("/upload/drive/v3/files/p"));
        Result<TtuResult> result;
        fixture.sync->sync_book(library.book,
                                forced ? std::optional{SyncDirection::export_to_ttu} : std::nullopt,
                                options_for(mode), result.receive());
        QTRY_VERIFY(requested(fixture.server, "/upload/drive/v3/files/p"));
        QVERIFY(!result.done);
        QVERIFY(library.bookmark(700, remote_ms + 50000));
        fixture.server.release();
        QTRY_VERIFY_WITH_TIMEOUT(result.done, 5000);
        QVERIFY(!result.error);
        QVERIFY(result.value);
        QCOMPARE(result.value->kind, TtuResult::Kind::exported);
        QCOMPARE(library.storage.load_bookmark(library.book.folder),
                 std::optional{bookmark_at(700, remote_ms + 50000)});
        QCOMPARE(read_baseline(library),
                 (std::optional{TtuBaseline{remote_ms + 2000, remote_ms + 2000}}));

        const auto next = fixture.run(std::nullopt, options_for("close"));
        QVERIFY(!next.error);
        QCOMPARE(next.value,
                 (std::optional{TtuResult{TtuResult::Kind::exported, "Display Title", 700}}));
        const auto writes = uploads(fixture.server);
        QVERIFY(std::ranges::any_of(writes, [](const auto* request) {
            return request->metadata.value("name").toString() ==
                QStringLiteral("progress_1_6_1690000050000_0.7.json");
        }));
        QCOMPARE(read_baseline(library),
                 (std::optional{TtuBaseline{remote_ms + 50000, remote_ms + 50000}}));
    }

    // A page the reader saves while a pull waits on Drive survives: the
    // import writes nothing and reports skipped, whether the decision chose
    // the pull or the user requested it.
    void pull_keeps_a_page_saved_during_the_sync_data() {
        QTest::addColumn<bool>("forced");
        QTest::newRow("chosen pull") << false;
        QTest::newRow("requested import") << true;
    }

    void pull_keeps_a_page_saved_during_the_sync() {
        QFETCH(bool, forced);
        Fixture fixture;
        QVERIFY(fixture.start());
        auto& library = fixture.library;
        QVERIFY(library.bookmark(100, remote_ms - 1000));
        fixture.server.hold_next(QStringLiteral("/drive/v3/files/p"));
        Result<TtuResult> result;
        fixture.sync->sync_book(
            library.book, forced ? std::optional{SyncDirection::import_from_ttu} : std::nullopt,
            options_for("open"), result.receive());
        QTRY_VERIFY(requested(fixture.server, "/drive/v3/files/p"));
        QVERIFY(!result.done);
        QVERIFY(library.bookmark(333, remote_ms + 50000));
        fixture.server.release();
        QTRY_VERIFY_WITH_TIMEOUT(result.done, 5000);
        QVERIFY(!result.error);
        QVERIFY(result.value);
        QCOMPARE(result.value->kind, TtuResult::Kind::skipped);
        QCOMPARE(library.storage.load_bookmark(library.book.folder),
                 std::optional{bookmark_at(333, remote_ms + 50000)});
        QVERIFY(!std::filesystem::exists(baseline_path(library)));
        QCOMPARE(library.storage.load_sasayaki_playback(library.book.folder), std::nullopt);
        QVERIFY(local_days(library).empty());
    }

    // Importing a book from Drive records the imported position.
    void drive_book_import_records_the_baseline() {
        FakeDriveServer server;
        QVERIFY(server.start());
        server.enable_tree();
        seed_folders(server);
        seed_media(server);
        server.put_file("zip", "bookdata_1_6_fixture.zip", "book-id", "PK", "application/zip");
        Library library;
        QVERIFY(library.root.isValid());
        auto transport = transport_for(server);
        TtuDrive drive(*transport);
        BookDataConverter converter;
        converter.import_zip = [&](const auto&, const auto&) -> TtuExportOutcome {
            return TtuExportOutcome{.zip = library.start() ? std::optional{library.path()}
                                                           : std::nullopt,
                                    .error = std::nullopt};
        };
        TtuSync sync(drive, library.storage, std::move(converter), 0, QTimeZone::utc());
        std::vector<DriveFile> files{{"zip", "bookdata_1_6_fixture.zip", {}, {}},
                                     {"p", "progress_1_6_1690000000000_0.25.json", {}, {}}};
        Result<std::filesystem::path> result;
        sync.import_google_drive_book(DriveSyncFiles(std::move(files)), false, false, {},
                                      result.receive());
        QTRY_VERIFY(result.done);
        QVERIFY(!result.error);
        const auto saved = library.storage.load_bookmark(library.book.folder);
        QVERIFY(saved);
        const auto stored_ms = bookmark_milliseconds(*saved);
        QVERIFY(stored_ms);
        QCOMPARE(read_baseline(library), (std::optional{TtuBaseline{*stored_ms, remote_ms}}));
    }
};

QTEST_GUILESS_MAIN(TtuConflictTest)
#include "tst_ttu_conflict.moc"
