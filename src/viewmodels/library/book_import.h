// SPDX-License-Identifier: GPL-3.0-or-later
//
// The import of EPUB files into the library: one queue for the application, so
// it goes on when the page it was started on is left and the next page shows
// it. The files are imported one after another off the interface thread; a file
// that fails does not stop the others. Quitting finishes the current file and
// drops the rest.

#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace niratan::viewmodels {

class BookImport : public QObject {
    Q_OBJECT

   public:
    static BookImport& shared();

    // Files added during an import are imported after the ones before them.
    void add(const QList<QUrl>& files);
    // Drops the files not begun yet; the finished ones stay in the library.
    void cancel();
    // "Importing 2 of 5…"; empty while nothing is imported.
    QString progress() const;
    // The names of the files that failed in the finished import, once.
    QStringList take_failures();

   signals:
    void progressChanged();
    // `added` is whether the library has new books.
    void finished(bool added);

   private:
    BookImport() = default;
    void import_next();

    QList<QUrl> files_;
    qsizetype current_ = 0;
    bool added_ = false;
    QStringList failures_;
};

}  // namespace niratan::viewmodels
