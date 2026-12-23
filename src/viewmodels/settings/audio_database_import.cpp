// SPDX-License-Identifier: GPL-3.0-or-later

#include "audio_database_import.h"

#include <QCoreApplication>
#include <QMetaObject>

#include "services/audio/local_audio_database.h"
#include "viewmodels/run_in_background.h"

namespace niratan::viewmodels {

AudioDatabaseImport& AudioDatabaseImport::shared() {
    static AudioDatabaseImport instance;
    return instance;
}

void AudioDatabaseImport::start(const QUrl& file) {
    if (running()) {
        return;
    }
    stop_ = std::make_shared<std::atomic_bool>(false);
    percent_ = 0;
    error_.clear();
    emit changed();
    connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this,
            &AudioDatabaseImport::cancel, Qt::UniqueConnection);

    const auto report = [this](int percent) {
        QMetaObject::invokeMethod(
            this,
            [this, percent] {
                percent_ = percent;
                emit changed();
            },
            Qt::QueuedConnection);
    };
    run_in_background(
        QCoreApplication::instance(),
        [source = file.toLocalFile(),
         target = QString::fromStdString(audio::local_audio_database_path()), stop = stop_,
         report] { return audio::import_local_audio_database(source, target, *stop, report); },
        [this](const audio::DatabaseImportResult& result) {
            using Outcome = audio::DatabaseImportResult::Outcome;
            stop_.reset();
            if (result.outcome == Outcome::not_a_database) {
                error_ = tr("This file is not a complete word-audio database, so nothing was "
                            "changed. Choose the android.db file made for AnkiConnect Android.");
            } else if (result.outcome == Outcome::not_copied) {
                error_ = tr("The database could not be copied, so nothing was changed: %1")
                             .arg(result.reason);
            }
            emit changed();
        });
}

void AudioDatabaseImport::cancel() {
    if (stop_) {
        stop_->store(true);
    }
}

bool AudioDatabaseImport::running() const {
    return stop_ != nullptr;
}

int AudioDatabaseImport::percent() const {
    return percent_;
}

QString AudioDatabaseImport::error() const {
    return error_;
}

}  // namespace niratan::viewmodels
