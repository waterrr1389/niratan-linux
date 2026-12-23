// SPDX-License-Identifier: GPL-3.0-or-later
//
// The videos of a season with the subtitle each is to get, and then with what
// became of it. A list model, so that a tick or a finished download changes its
// own row and the keyboard stays where it is.

#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QString>
#include <QtQml/qqmlregistration.h>

namespace niratan::viewmodels {

struct SeasonRow {
    // What a run made of the row; none before one.
    enum class Progress { none, waiting, running, saved, failed, canceled };

    QString video;
    // The file it gets; empty when there is none.
    QString file;
    // About the file, or why there is none.
    QString detail;
    bool ticked = false;
    Progress progress = Progress::none;

    bool operator==(const SeasonRow&) const = default;
};

class SeasonRowsModel : public QAbstractListModel {
    Q_OBJECT
    QML_ANONYMOUS

   public:
    enum Role { VideoRole = Qt::UserRole, FileRole, DetailRole, TickedRole, ProgressRole };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex& parent = {}) const override;
    // video, file, detail, ticked, and progress as "", "waiting", "running",
    // "saved", "failed" or "canceled".
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    const QList<SeasonRow>& rows() const { return rows_; }
    // Changes the rows in place when there are as many as before.
    void set_rows(const QList<SeasonRow>& rows);
    void set_row(qsizetype index, const SeasonRow& row);

   private:
    QList<SeasonRow> rows_;
};

}  // namespace niratan::viewmodels
