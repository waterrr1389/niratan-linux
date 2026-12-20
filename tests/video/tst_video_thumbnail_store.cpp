// SPDX-License-Identifier: GPL-3.0-or-later
//
// Every generator is injected: no test starts a real ffmpeg, and the ffmpeg case
// runs a script that records its arguments and writes stdout.

#include "services/video/thumbnail_scheduler.h"
#include "services/video/thumbnail_store.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QWaitCondition>

#include "../support/file_io.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>
#include <thread>

using namespace niratan::video;

namespace {

QString qs(const std::filesystem::path& path) {
    return QString::fromStdString(path.string());
}

std::filesystem::path fs(const QString& path) {
    return std::filesystem::path(path.toStdString());
}

bool write_file(const QString& path, const QByteArray& bytes) {
    if (path.isEmpty()) {
        return false;
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
        file.write(bytes) == bytes.size();
}

using niratan::test::read_file;

ThumbnailRequest request_for(const QString& path, qint64 file_size = 1024,
                             std::optional<qint64> modified_msecs = std::nullopt) {
    ThumbnailRequest request;
    request.path = path;
    request.file_size = file_size;
    if (modified_msecs) {
        request.modified_at = QDateTime::fromMSecsSinceEpoch(*modified_msecs);
    }
    return request;
}

// A generator that can block inside generate() so a test can inspect the
// queue, and that honours the cancellation flag.
class FakeGenerator : public ThumbnailGenerator {
   public:
    QByteArray generate(const QString& path, int maximum_dimension,
                        const ThumbnailCancelled& is_cancelled) override {
        {
            QMutexLocker locker(&mutex_);
            ++active_;
            max_active_ = std::max(max_active_, active_);
            starts_.append(path);
            maximum_dimensions_.append(maximum_dimension);
            worker_thread_ = QThread::currentThread();
            condition_.wakeAll();
        }
        bool cancelled = false;
        {
            QMutexLocker locker(&mutex_);
            while (blocking_ && !released_) {
                if (is_cancelled && is_cancelled()) {
                    cancelled = true;
                    break;
                }
                condition_.wait(locker.mutex(), 10);
            }
            if (is_cancelled && is_cancelled()) {
                cancelled = true;
            }
            --active_;
            condition_.wakeAll();
        }
        if (cancelled) {
            return {};
        }
        {
            QMutexLocker locker(&mutex_);
            if (fail_paths_.contains(path)) {
                return {};
            }
            return payloads_.value(path, QByteArrayLiteral("PNG-DATA"));
        }
    }

    void set_blocking(bool blocking) {
        QMutexLocker locker(&mutex_);
        blocking_ = blocking;
    }

    void release() {
        QMutexLocker locker(&mutex_);
        released_ = true;
        condition_.wakeAll();
    }

    void fail_for(const QString& path) {
        QMutexLocker locker(&mutex_);
        fail_paths_.insert(path);
    }

    bool wait_for_starts(int count, int timeout_ms = 5000) {
        QMutexLocker locker(&mutex_);
        const auto deadline =
            std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
        while (starts_.size() < count) {
            if (std::chrono::steady_clock::now() >= deadline) {
                return false;
            }
            condition_.wait(locker.mutex(), 10);
        }
        return true;
    }

    int start_count() {
        QMutexLocker locker(&mutex_);
        return static_cast<int>(starts_.size());
    }

    QStringList starts() {
        QMutexLocker locker(&mutex_);
        return starts_;
    }

    QList<int> maximum_dimensions() {
        QMutexLocker locker(&mutex_);
        return maximum_dimensions_;
    }

    int max_active() {
        QMutexLocker locker(&mutex_);
        return max_active_;
    }

    QThread* worker_thread() {
        QMutexLocker locker(&mutex_);
        return worker_thread_;
    }

   private:
    QMutex mutex_;
    QWaitCondition condition_;
    bool blocking_ = false;
    bool released_ = false;
    int active_ = 0;
    int max_active_ = 0;
    QStringList starts_;
    QList<int> maximum_dimensions_;
    QThread* worker_thread_ = nullptr;
    QSet<QString> fail_paths_;
    QHash<QString, QByteArray> payloads_;
};

// Waiters are collected from callbacks on the scheduler's thread.
struct Collector {
    QVector<QString> tags;
    QVector<std::optional<std::filesystem::path>> values;

    ThumbnailScheduler::Completion sink(const QString& tag) {
        return [this, tag](std::optional<std::filesystem::path> value) {
            tags.append(tag);
            values.append(std::move(value));
        };
    }

    int count(const QString& tag) const {
        int total = 0;
        for (const auto& value : tags) {
            if (value == tag) {
                ++total;
            }
        }
        return total;
    }

    std::optional<std::filesystem::path> value_for(const QString& tag) const {
        for (qsizetype index = 0; index < tags.size(); ++index) {
            if (tags.at(index) == tag) {
                return values.at(index);
            }
        }
        return std::nullopt;
    }

    bool has(const QString& tag) const { return count(tag) > 0; }

    bool is_empty(const QString& tag) const {
        for (qsizetype index = 0; index < tags.size(); ++index) {
            if (tags.at(index) == tag) {
                return !values.at(index).has_value();
            }
        }
        return false;
    }
};

// The scheduler cases' setup: a blocking fake generator behind a store in a
// temporary directory, and the paths of two videos the case writes itself. A
// case checks ready() before using the members.
struct BlockingScheduler {
    QTemporaryDir dir;
    std::shared_ptr<FakeGenerator> generator = std::make_shared<FakeGenerator>();
    std::shared_ptr<ThumbnailStore> store =
        std::make_shared<ThumbnailStore>(fs(dir.path()), generator);
    ThumbnailScheduler scheduler{blocking(generator, store)};
    const QString first = dir.filePath(QStringLiteral("first.mkv"));
    const QString second = dir.filePath(QStringLiteral("second.mkv"));

    bool ready() const { return dir.isValid(); }

   private:
    // The generator blocks from before the scheduler exists.
    static std::shared_ptr<ThumbnailStore> blocking(const std::shared_ptr<FakeGenerator>& generator,
                                                    const std::shared_ptr<ThumbnailStore>& store) {
        generator->set_blocking(true);
        return store;
    }
};

QString fake_ffmpeg(const QTemporaryDir& dir, const QByteArray& body) {
    const QString path = dir.filePath(QStringLiteral("ffmpeg"));
    write_file(path, "#!/bin/sh\n" + body);
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return path;
}

QStringList recorded_lines(const QString& path) {
    const QByteArray bytes = read_file(path);
    return QString::fromUtf8(bytes).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
}

}  // namespace

class VideoThumbnailStoreTest : public QObject {
    Q_OBJECT

   private slots:
    void cacheKeyUsesPathSizeAndModified() {
        QCOMPARE(thumbnail_cache_key(request_for(QStringLiteral("/videos/clip.mkv"))),
                 QStringLiteral("bb4a00d9225b5d2e"));
        QCOMPARE(thumbnail_cache_key(
                     request_for(QStringLiteral("/videos/clip.mkv"), 1024, 1700000000000)),
                 QStringLiteral("cfb4fe6455d7cf42"));
        QCOMPARE(thumbnail_cache_key(
                     request_for(QStringLiteral("/videos/clip.mkv"), 1025, 1700000000000)),
                 QStringLiteral("a4447ce68e06ce5b"));
        QCOMPARE(thumbnail_cache_key(
                     request_for(QStringLiteral("/videos/日本語.mkv"), 2048, 1700000000500)),
                 QStringLiteral("db5925faa8f6c7d6"));
        QCOMPARE(thumbnail_cache_key(
                     request_for(QStringLiteral("/videos/clip.mkv"), 1024, 1699999999500)),
                 QStringLiteral("33d8a3947164ba6a"));
        QCOMPARE(thumbnail_cache_key(request_for(QStringLiteral("/videos/clip.mkv"), 1024, -500)),
                 QStringLiteral("cab308e72f08b93c"));
        QCOMPARE(thumbnail_cache_key(
                     request_for(QStringLiteral("/videos/clip.mkv"), 1024, -1700000000000)),
                 QStringLiteral("e002793b6d0e8799"));
    }

    void generateUrlHandlesCacheHitMissingSourceAndFailure() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        auto generator = std::make_shared<FakeGenerator>();
        const auto cache_directory = fs(dir.path()) / "cache";
        ThumbnailStore store(cache_directory, generator);

        const QString source = dir.filePath(QStringLiteral("clip.mkv"));
        QVERIFY(write_file(source, "video"));
        const auto request = request_for(source);
        const auto generated = store.generate_url(request);
        QVERIFY(generated.has_value());
        QCOMPARE(qs(*generated), qs(store.cache_url(request)));
        QCOMPARE(read_file(qs(*generated)), QByteArrayLiteral("PNG-DATA"));
        QCOMPARE(generator->start_count(), 1);
        QCOMPARE(generator->starts(), QStringList({source}));
        QCOMPARE(QDir(qs(cache_directory)).entryList(QDir::Files | QDir::NoDotAndDotDot),
                 QStringList({qs(store.cache_url(request).filename())}));
        QCOMPARE(generator->maximum_dimensions().value(0), 384);

        QVERIFY(write_file(qs(store.cache_url(request)), "old"));
        const auto hit = store.generate_url(request);
        QVERIFY(hit.has_value());
        QCOMPARE(read_file(qs(*hit)), QByteArrayLiteral("old"));
        QCOMPARE(generator->start_count(), 1);

        const auto missing = store.generate_url(request_for(dir.filePath("absent.mkv")));
        QVERIFY(!missing.has_value());
        QCOMPARE(generator->start_count(), 1);

        const QString failed = dir.filePath(QStringLiteral("failed.mkv"));
        QVERIFY(write_file(failed, "video"));
        generator->fail_for(failed);
        const auto failed_request = request_for(failed);
        QVERIFY(!store.generate_url(failed_request).has_value());
        QVERIFY(!std::filesystem::exists(store.cache_url(failed_request)));
        QCOMPARE(QDir(qs(cache_directory)).entryList(QDir::Files | QDir::NoDotAndDotDot),
                 QStringList({qs(store.cache_url(request).filename())}));
        QCOMPARE(generator->start_count(), 2);

        const QString blocked = dir.filePath(QStringLiteral("blocked"));
        QVERIFY(write_file(blocked, "not a directory"));
        ThumbnailStore failing_store(fs(blocked), generator);
        const QString unwritable = dir.filePath(QStringLiteral("unwritable.mkv"));
        QVERIFY(write_file(unwritable, "video"));
        QVERIFY(!failing_store.generate_url(request_for(unwritable)).has_value());
        QCOMPARE(generator->start_count(), 3);
    }

    void runsOneJobAtATimeAndSharesDuplicateRequests() {
        BlockingScheduler fixture;
        QVERIFY(fixture.ready());
        auto& [dir, generator, store, scheduler, first, second] = fixture;
        QVERIFY(write_file(first, "video"));
        QVERIFY(write_file(second, "video"));

        Collector collector;
        scheduler.request(request_for(first), ThumbnailRequestMode::generate_if_missing,
                          collector.sink("first"));
        QVERIFY(generator->wait_for_starts(1));
        scheduler.request(request_for(second), ThumbnailRequestMode::generate_if_missing,
                          collector.sink("second"));
        scheduler.request(request_for(first), ThumbnailRequestMode::generate_if_missing,
                          collector.sink("duplicate"));
        QCOMPARE(generator->start_count(), 1);
        QCOMPARE(generator->max_active(), 1);

        generator->release();
        QTRY_COMPARE(collector.count("first"), 1);
        QTRY_COMPARE(collector.count("duplicate"), 1);
        QTRY_COMPARE(collector.count("second"), 1);
        QCOMPARE(qs(*collector.value_for("first")), qs(store->cache_url(request_for(first))));
        QVERIFY(collector.value_for("duplicate").has_value());
        QCOMPARE(qs(*collector.value_for("first")), qs(*collector.value_for("duplicate")));
        QCOMPARE(generator->start_count(), 2);
        QCOMPARE(generator->starts(), QStringList({first, second}));
        QCOMPARE(generator->max_active(), 1);
        QVERIFY(generator->worker_thread() != QThread::currentThread());
    }

    void suspendCancelsRunningAndPendingWork() {
        BlockingScheduler fixture;
        QVERIFY(fixture.ready());
        auto& [dir, generator, store, scheduler, first, second] = fixture;
        const QString third = dir.filePath(QStringLiteral("third.mkv"));
        QVERIFY(write_file(first, "video"));
        QVERIFY(write_file(second, "video"));
        QVERIFY(write_file(third, "video"));

        Collector collector;
        scheduler.request(request_for(first), ThumbnailRequestMode::generate_if_missing,
                          collector.sink("first"));
        QVERIFY(generator->wait_for_starts(1));
        scheduler.request(request_for(second), ThumbnailRequestMode::generate_if_missing,
                          collector.sink("second"));
        scheduler.suspend(ThumbnailSuspendReason::playback);
        QTRY_COMPARE(collector.count("first"), 1);
        QTRY_COMPARE(collector.count("second"), 1);
        QVERIFY(collector.is_empty("first"));
        QVERIFY(collector.is_empty("second"));
        QVERIFY(!std::filesystem::exists(store->cache_url(request_for(first))));
        QVERIFY(!std::filesystem::exists(store->cache_url(request_for(second))));

        scheduler.request(request_for(third), ThumbnailRequestMode::generate_if_missing,
                          collector.sink("refused"));
        QTRY_COMPARE(collector.count("refused"), 1);
        QVERIFY(collector.is_empty("refused"));
        QCOMPARE(generator->start_count(), 1);

        scheduler.resume(ThumbnailSuspendReason::playback);
        generator->release();
        scheduler.request(request_for(third), ThumbnailRequestMode::generate_if_missing,
                          collector.sink("resumed"));
        QTRY_COMPARE(collector.count("resumed"), 1);
        QCOMPARE(generator->start_count(), 2);
        QVERIFY(collector.value_for("resumed").has_value());
    }

    void cancellingOneWaiterKeepsTheSharedJob() {
        BlockingScheduler fixture;
        QVERIFY(fixture.ready());
        auto& [dir, generator, store, scheduler, first, second] = fixture;
        QVERIFY(write_file(first, "video"));
        QVERIFY(write_file(second, "video"));

        Collector collector;
        scheduler.request(request_for(first), ThumbnailRequestMode::generate_if_missing,
                          collector.sink("first"));
        QVERIFY(generator->wait_for_starts(1));
        const quint64 kept = scheduler.request(
            request_for(second), ThumbnailRequestMode::generate_if_missing, collector.sink("kept"));
        const quint64 cancelled =
            scheduler.request(request_for(second), ThumbnailRequestMode::generate_if_missing,
                              collector.sink("cancelled"));
        QVERIFY(kept != 0);
        QVERIFY(cancelled != 0);
        QVERIFY(kept != cancelled);
        scheduler.cancel_request(cancelled);
        QTRY_COMPARE(collector.count("cancelled"), 1);
        QVERIFY(collector.is_empty("cancelled"));

        generator->release();
        QTRY_COMPARE(collector.count("first"), 1);
        QTRY_COMPARE(collector.count("kept"), 1);
        QVERIFY(collector.value_for("kept").has_value());
        QCOMPARE(qs(*collector.value_for("kept")), qs(store->cache_url(request_for(second))));
        QCOMPARE(generator->start_count(), 2);
    }

    void cancellingTheLastWaiterDropsTheJob() {
        BlockingScheduler fixture;
        QVERIFY(fixture.ready());
        auto& [dir, generator, store, scheduler, first, second] = fixture;
        QVERIFY(write_file(first, "video"));
        QVERIFY(write_file(second, "video"));

        Collector collector;
        scheduler.request(request_for(first), ThumbnailRequestMode::generate_if_missing,
                          collector.sink("first"));
        QVERIFY(generator->wait_for_starts(1));
        const quint64 id =
            scheduler.request(request_for(second), ThumbnailRequestMode::generate_if_missing,
                              collector.sink("second"));
        QVERIFY(id != 0);
        scheduler.cancel_request(id);
        QTRY_COMPARE(collector.count("second"), 1);
        QVERIFY(collector.is_empty("second"));

        generator->release();
        QTRY_COMPARE(collector.count("first"), 1);
        QCOMPARE(generator->start_count(), 1);
        QVERIFY(!std::filesystem::exists(store->cache_url(request_for(second))));
    }

    void ffmpegReadsPngFromStdoutAndFallsBackToTheFirstFrame() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString args_file = dir.filePath(QStringLiteral("args.txt"));
        const QString ss_file = dir.filePath(QStringLiteral("ss.txt"));
        qputenv("ARGS_FILE", args_file.toUtf8());
        qputenv("SS_FILE", ss_file.toUtf8());
        const QString executable =
            fake_ffmpeg(dir,
                        "printf '%s\\n' \"$@\" >> \"$ARGS_FILE\"\n"
                        "ss=''\n"
                        "prev=''\n"
                        "for a in \"$@\"; do\n"
                        "  if [ \"$prev\" = '-ss' ]; then ss=\"$a\"; fi\n"
                        "  prev=\"$a\"\n"
                        "done\n"
                        "printf '%s\\n' \"$ss\" >> \"$SS_FILE\"\n"
                        "if [ \"$ss\" = '5' ]; then\n"
                        "  [ \"${FIVE:-0}\" = 1 ] && printf '%s' \"$FIVE_BYTES\"\n"
                        "else\n"
                        "  [ \"${ZERO:-1}\" = 1 ] && printf '%s' \"$ZERO_BYTES\"\n"
                        "fi\n"
                        "exit ${FAKE_EXIT:-0}\n");
        FfmpegThumbnailGenerator generator(executable);
        const QString source = dir.filePath(QStringLiteral("clip.mkv"));
        QVERIFY(write_file(source, "video"));

        qputenv("FIVE_BYTES", QByteArray("\x89PNG\r\n\x1a\nFIVE"));
        qputenv("ZERO_BYTES", QByteArray("\x89PNG\r\n\x1a\nZERO"));
        qputenv("FIVE", "1");
        qputenv("ZERO", "1");
        QCOMPARE(generator.generate(source, 384, {}), QByteArray("\x89PNG\r\n\x1a\nFIVE"));
        QCOMPARE(recorded_lines(ss_file), QStringList({QStringLiteral("5")}));

        qputenv("FIVE", "0");
        QFile::remove(ss_file);
        QCOMPARE(generator.generate(source, 384, {}), QByteArray("\x89PNG\r\n\x1a\nZERO"));
        QCOMPARE(recorded_lines(ss_file), QStringList({QStringLiteral("5"), QStringLiteral("0")}));

        qputenv("ZERO", "0");
        QCOMPARE(generator.generate(source, 384, {}), QByteArray{});
        qputenv("FAKE_EXIT", "1");
        QCOMPARE(generator.generate(source, 384, {}), QByteArray{});

        const QStringList arguments = recorded_lines(args_file);
        QVERIFY(!arguments.isEmpty());
        QVERIFY(arguments.contains(QStringLiteral("-nostdin")));
        QVERIFY(arguments.contains(QStringLiteral("image2pipe")));
        QVERIFY(arguments.contains(QStringLiteral(
            "scale='min(384,iw)':'min(384,ih)':force_original_aspect_ratio=decrease")));
    }

    // A failed or non-PNG ffmpeg run caches nothing.
    void ffmpeg_failure_with_stdout_is_not_cached() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString executable = fake_ffmpeg(dir, "printf '%s' 'PARTIAL'\nexit 1\n");
        FfmpegThumbnailGenerator generator(executable);
        const QString source = dir.filePath(QStringLiteral("clip.mkv"));
        QVERIFY(write_file(source, "video"));
        QCOMPARE(generator.generate(source, 384, {}), QByteArray{});
        ThumbnailStore store(fs(dir.path()),
                             std::make_shared<FfmpegThumbnailGenerator>(executable));
        const auto request = request_for(source, 5);
        QVERIFY(!store.generate_url(request, {}).has_value());
        QVERIFY(!QFileInfo::exists(qs(store.cache_url(request))));
    }

    void ffmpeg_non_png_stdout_is_not_cached() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString executable = fake_ffmpeg(dir, "printf '%s' 'not a png'\n");
        FfmpegThumbnailGenerator generator(executable);
        const QString source = dir.filePath(QStringLiteral("clip.mkv"));
        QVERIFY(write_file(source, "video"));
        QCOMPARE(generator.generate(source, 384, {}), QByteArray{});
        ThumbnailStore store(fs(dir.path()),
                             std::make_shared<FfmpegThumbnailGenerator>(executable));
        const auto request = request_for(source, 5);
        QVERIFY(!store.generate_url(request, {}).has_value());
        QVERIFY(!QFileInfo::exists(qs(store.cache_url(request))));
    }

    void ffmpegCancellationKillsTheProcess() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString marker = dir.filePath(QStringLiteral("started"));
        qputenv("MARKER", marker.toUtf8());
        const QString executable = fake_ffmpeg(dir,
                                               "printf started > \"$MARKER\"\n"
                                               "sleep 30\n"
                                               "printf '%s' 'LATE'\n");
        FfmpegThumbnailGenerator generator(executable);
        const QString source = dir.filePath(QStringLiteral("clip.mkv"));
        QVERIFY(write_file(source, "video"));

        std::atomic<bool> cancelled{false};
        std::optional<QByteArray> result;
        const auto started = std::chrono::steady_clock::now();
        std::thread worker([&] {
            result = generator.generate(source, 384, [&cancelled] { return cancelled.load(); });
        });
        const bool marker_seen = QTest::qWaitFor([&] { return QFileInfo::exists(marker); }, 5000);
        cancelled = true;
        worker.join();
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 std::chrono::steady_clock::now() - started)
                                 .count();
        QVERIFY(marker_seen);
        QVERIFY(result.has_value());
        QVERIFY(result->isEmpty());
        QVERIFY(elapsed < 5000);
    }
};

QTEST_GUILESS_MAIN(VideoThumbnailStoreTest)
#include "tst_video_thumbnail_store.moc"
