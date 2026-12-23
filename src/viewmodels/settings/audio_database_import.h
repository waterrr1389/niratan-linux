// SPDX-License-Identifier: GPL-3.0-or-later
//
// The import of the local word-audio database: one for the application, so it
// goes on when the settings page is left, and the page shows it again when it
// is reopened. Quitting stops it and the old database stays.

#pragma once

#include <QObject>
#include <QString>
#include <QUrl>

#include <atomic>
#include <memory>

namespace niratan::viewmodels {

class AudioDatabaseImport : public QObject {
    Q_OBJECT

   public:
    static AudioDatabaseImport& shared();

    // Ignored while an import runs.
    void start(const QUrl& file);
    void cancel();
    bool running() const;
    int percent() const;
    // Why the last import failed, until the next one.
    QString error() const;

   signals:
    void changed();

   private:
    AudioDatabaseImport() = default;

    // Set to stop the running import; null while none runs.
    std::shared_ptr<std::atomic_bool> stop_;
    int percent_ = 0;
    QString error_;
};

}  // namespace niratan::viewmodels
