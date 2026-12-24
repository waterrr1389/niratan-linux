// SPDX-License-Identifier: GPL-3.0-or-later

#include "book_import.h"

#include <QCoreApplication>

#include <algorithm>
#include <utility>

#include "services/storage/app_roots.h"
#include "viewmodels/run_in_background.h"

namespace niratan::viewmodels {

BookImport& BookImport::shared() {
    static BookImport instance;
    return instance;
}

void BookImport::add(const QList<QUrl>& files) {
    if (files.isEmpty()) {
        return;
    }
    const bool idle = files_.isEmpty();
    for (const QUrl& file : files) {
        files_.append({file, {}});
    }
    start_if_idle(idle);
}

void BookImport::add_next(const QUrl& file, Done done) {
    const bool idle = files_.isEmpty();
    files_.insert(idle ? 0 : current_ + 1, {file, std::move(done)});
    start_if_idle(idle);
}

void BookImport::start_if_idle(bool idle) {
    emit progressChanged();
    if (idle) {
        books::BookStorage(storage::data_root()).remove_unfinished_imports();
        import_next();
    }
}

void BookImport::cancel() {
    if (files_.isEmpty()) {
        return;
    }
    files_.erase(std::remove_if(files_.begin() + current_ + 1, files_.end(),
                                [](const Job& job) { return !job.done; }),
                 files_.end());
    emit progressChanged();
}

QString BookImport::progress() const {
    if (files_.isEmpty()) {
        return {};
    }
    return files_.size() == 1 ? tr("Importing %1…").arg(files_.first().file.fileName())
                              : tr("Importing %1 of %2…").arg(current_ + 1).arg(files_.size());
}

QStringList BookImport::take_failures() {
    return files_.isEmpty() ? std::exchange(failures_, {}) : QStringList();
}

QStringList BookImport::take_duplicates() {
    return files_.isEmpty() ? std::exchange(duplicates_, {}) : QStringList();
}

void BookImport::import_next() {
    const auto [file, done] = files_.at(current_);
    run_in_background(
        QCoreApplication::instance(),
        [storage = books::BookStorage(storage::data_root()),
         path = file.toLocalFile().toStdString()] { return storage.import_book(path); },
        [this, file, done](const books::ImportResult& result) {
            added_ |= result.book.has_value();
            if (done) {
                done(result);
            } else if (result.already_exists) {
                duplicates_.append(file.fileName());
            } else if (!result.book) {
                failures_.append(file.fileName());
            }
            ++current_;
            if (current_ < files_.size()) {
                emit progressChanged();
                import_next();
                return;
            }
            files_.clear();
            current_ = 0;
            emit progressChanged();
            emit finished(std::exchange(added_, false));
        });
}

}  // namespace niratan::viewmodels
