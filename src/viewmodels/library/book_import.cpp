// SPDX-License-Identifier: GPL-3.0-or-later

#include "book_import.h"

#include <QCoreApplication>

#include <utility>

#include "services/books/book_storage.h"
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
    files_ += files;
    emit progressChanged();
    if (idle) {
        books::BookStorage(storage::data_root()).remove_unfinished_imports();
        import_next();
    }
}

void BookImport::cancel() {
    if (current_ + 1 < files_.size()) {
        files_.resize(current_ + 1);
        emit progressChanged();
    }
}

QString BookImport::progress() const {
    if (files_.isEmpty()) {
        return {};
    }
    return files_.size() == 1 ? tr("Importing %1…").arg(files_.first().fileName())
                              : tr("Importing %1 of %2…").arg(current_ + 1).arg(files_.size());
}

QStringList BookImport::take_failures() {
    return files_.isEmpty() ? std::exchange(failures_, {}) : QStringList();
}

void BookImport::import_next() {
    const QUrl file = files_.at(current_);
    run_in_background(
        QCoreApplication::instance(),
        [storage = books::BookStorage(storage::data_root()),
         path = file.toLocalFile().toStdString()] { return storage.import_book(path); },
        [this, file](const books::ImportResult& result) {
            if (result.book) {
                added_ = true;
            } else if (!result.already_exists) {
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
