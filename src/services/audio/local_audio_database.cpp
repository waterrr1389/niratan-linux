// SPDX-License-Identifier: GPL-3.0-or-later

#include "local_audio_database.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QTemporaryFile>
#include <QUrl>

#include <sqlite3.h>
#include <unistd.h>

#include <algorithm>
#include <filesystem>
#include <system_error>

#include "services/audio/local_audio.h"
#include "services/storage/app_roots.h"

namespace niratan::audio {

namespace {

constexpr QLatin1StringView kUnfinishedSuffix(".importing-");
constexpr qsizetype kCopyBlock = 4 * 1024 * 1024;

// Whether the file answers what LocalFileServer asks of it: a word in entries
// and a recording in android. SQLite refuses a file shorter than its header
// says, so a copy cut short does not pass.
bool is_word_audio_database(const QString& path) {
    // Immutable: SQLite writes no files of its own beside the copy.
    const QByteArray uri = "file:" + QUrl::toPercentEncoding(path, "/") + "?immutable=1";
    sqlite3* database = nullptr;
    bool usable = sqlite3_open_v2(uri.constData(), &database,
                                  SQLITE_OPEN_READONLY | SQLITE_OPEN_URI, nullptr) == SQLITE_OK;
    for (const char* query : {"SELECT expression, reading, source, file FROM entries LIMIT 1",
                              "SELECT source, file, data FROM android LIMIT 1"}) {
        sqlite3_stmt* statement = nullptr;
        usable = usable &&
            sqlite3_prepare_v2(database, query, -1, &statement, nullptr) == SQLITE_OK &&
            sqlite3_step(statement) == SQLITE_ROW;
        sqlite3_finalize(statement);
    }
    sqlite3_close(database);
    return usable;
}

}  // namespace

std::string local_audio_database_path() {
    const auto root = storage::data_root();
    return root.empty() ? std::string{} : (root / kLocalAudioPath).string();
}

QString local_audio_database_size() {
    const QFileInfo file(QString::fromStdString(local_audio_database_path()));
    return file.isFile() ? QLocale().formattedDataSize(file.size(), 2, QLocale::DataSizeSIFormat)
                         : QString{};
}

DatabaseImportResult import_local_audio_database(const QString& source, const QString& target,
                                                 const std::atomic_bool& stop,
                                                 const std::function<void(int)>& progress) {
    using Outcome = DatabaseImportResult::Outcome;
    QFile input(source);
    if (!input.open(QIODevice::ReadOnly)) {
        return {Outcome::not_copied, input.errorString()};
    }
    // Removes itself unless it is renamed.
    QTemporaryFile copy(target + kUnfinishedSuffix + QStringLiteral("XXXXXX"));
    if (!QDir().mkpath(QFileInfo(target).absolutePath()) || !copy.open()) {
        return {Outcome::not_copied, copy.errorString()};
    }
    const qint64 size = input.size();
    qint64 copied = 0;
    int percent = 0;
    QByteArray block(kCopyBlock, Qt::Uninitialized);
    for (;;) {
        if (stop) {
            return {Outcome::stopped, {}};
        }
        const qint64 count = input.read(block.data(), block.size());
        if (count < 0) {
            return {Outcome::not_copied, input.errorString()};
        }
        if (count == 0) {
            break;
        }
        if (copy.write(block.constData(), count) != count) {
            return {Outcome::not_copied, copy.errorString()};
        }
        copied += count;
        const int now = size > 0 ? int(std::min<qint64>(copied * 100 / size, 100)) : 0;
        if (now != percent) {
            percent = now;
            progress(percent);
        }
    }
    // On the disk before it replaces the old database, or a power cut could
    // leave the name on an empty file.
    if (!copy.flush() || ::fsync(copy.handle()) != 0) {
        return {Outcome::not_copied, copy.errorString()};
    }
    if (!is_word_audio_database(copy.fileName())) {
        return {Outcome::not_a_database, {}};
    }
    if (stop) {
        return {Outcome::stopped, {}};
    }
    // SQLite would read a journal of the old database into the new one.
    for (const auto* journal : {"-wal", "-shm", "-journal"}) {
        QFile::remove(target + QLatin1StringView(journal));
    }
    std::error_code error;
    std::filesystem::rename(copy.fileName().toStdString(), target.toStdString(), error);
    if (error) {
        return {Outcome::not_copied, QString::fromStdString(error.message())};
    }
    copy.setAutoRemove(false);
    return {};
}

void remove_unfinished_audio_imports() {
    const QFileInfo target(QString::fromStdString(local_audio_database_path()));
    QDir directory = target.dir();
    for (const QString& name : directory.entryList(
             {target.fileName() + kUnfinishedSuffix + QLatin1Char('*')}, QDir::Files)) {
        directory.remove(name);
    }
}

bool delete_local_audio_database() {
    const auto path = QString::fromStdString(local_audio_database_path());
    return path.isEmpty() || !QFile::exists(path) || QFile::remove(path);
}

}  // namespace niratan::audio
