// SPDX-License-Identifier: GPL-3.0-or-later
//
// A temporary android.db with the entries table of an imported local audio
// database, for the local audio and local file server tests. db stays null
// when the temporary directory or the database cannot be created, so a test
// checks it before use. A test that needs more tables creates them with
// execute.

#pragma once

#include <sqlite3.h>

#include <QString>
#include <QTemporaryDir>

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace niratan::test {

struct AndroidDatabase {
    QTemporaryDir directory;
    std::string path;
    sqlite3* db = nullptr;

    AndroidDatabase() {
        if (!directory.isValid()) {
            return;
        }
        path = directory.filePath(QStringLiteral("android.db")).toStdString();
        if (sqlite3_open(path.c_str(), &db) != SQLITE_OK) {
            sqlite3_close(db);
            db = nullptr;
            return;
        }
        execute("CREATE TABLE entries (expression TEXT, reading TEXT, source TEXT, file TEXT)");
    }

    ~AndroidDatabase() {
        if (db != nullptr) {
            sqlite3_close(db);
        }
    }

    AndroidDatabase(const AndroidDatabase&) = delete;
    AndroidDatabase& operator=(const AndroidDatabase&) = delete;

    void execute(const char* sql) { sqlite3_exec(db, sql, nullptr, nullptr, nullptr); }

    void add_entry(std::string_view expression, std::string_view reading, std::string_view source,
                   std::string_view file) {
        sqlite3_stmt* statement = nullptr;
        if (sqlite3_prepare_v2(db, "INSERT INTO entries VALUES (?, ?, ?, ?)", -1, &statement,
                               nullptr) != SQLITE_OK) {
            return;
        }
        const std::array<std::string_view, 4> values{expression, reading, source, file};
        for (std::size_t index = 0; index < values.size(); ++index) {
            sqlite3_bind_text(statement, static_cast<int>(index + 1), values[index].data(),
                              static_cast<int>(values[index].size()), SQLITE_TRANSIENT);
        }
        sqlite3_step(statement);
        sqlite3_finalize(statement);
    }
};

}  // namespace niratan::test
