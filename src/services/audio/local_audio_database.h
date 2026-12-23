// SPDX-License-Identifier: GPL-3.0-or-later
//
// The imported word-audio database. An import copies the file beside the
// database in use, checks the copy and then puts it in place in one step, so
// any failure leaves the old database as it was. A reader that has the old one
// open keeps reading it. A missing database is not an error on deletion.

#pragma once

#include <QString>

#include <atomic>
#include <functional>
#include <string>

namespace niratan::audio {

struct DatabaseImportResult {
    enum class Outcome { imported, stopped, not_copied, not_a_database };

    Outcome outcome = Outcome::imported;
    // The system's reason when the copy failed.
    QString reason;
};

std::string local_audio_database_path();
QString local_audio_database_size();
// Blocks until the copy is in place; for a worker thread. `progress` receives
// each new percentage on that thread. Setting `stop` ends the import.
DatabaseImportResult import_local_audio_database(const QString& source, const QString& target,
                                                 const std::atomic_bool& stop,
                                                 const std::function<void(int)>& progress);
// Removes the copies of imports the application did not live to finish. Not
// for use during an import.
void remove_unfinished_audio_imports();
bool delete_local_audio_database();

}  // namespace niratan::audio
