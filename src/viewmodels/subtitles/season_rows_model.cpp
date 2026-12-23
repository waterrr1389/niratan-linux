// SPDX-License-Identifier: GPL-3.0-or-later

#include "season_rows_model.h"

namespace niratan::viewmodels {

int SeasonRowsModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : int(rows_.size());
}

QVariant SeasonRowsModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= rows_.size()) {
        return {};
    }
    const SeasonRow& row = rows_.at(index.row());
    switch (role) {
        case VideoRole:
            return row.video;
        case FileRole:
            return row.file;
        case DetailRole:
            return row.detail;
        case TickedRole:
            return row.ticked;
        case ProgressRole: {
            static const QStringList names{"", "waiting", "running", "saved", "failed", "canceled"};
            return names.at(int(row.progress));
        }
        default:
            return {};
    }
}

QHash<int, QByteArray> SeasonRowsModel::roleNames() const {
    return {{VideoRole, "video"},
            {FileRole, "file"},
            {DetailRole, "detail"},
            {TickedRole, "ticked"},
            {ProgressRole, "progress"}};
}

void SeasonRowsModel::set_rows(const QList<SeasonRow>& rows) {
    if (rows.size() != rows_.size()) {
        beginResetModel();
        rows_ = rows;
        endResetModel();
        return;
    }
    for (qsizetype index = 0; index < rows.size(); ++index) {
        set_row(index, rows.at(index));
    }
}

void SeasonRowsModel::set_row(qsizetype index, const SeasonRow& row) {
    if (rows_.at(index) != row) {
        rows_[index] = row;
        emit dataChanged(createIndex(int(index), 0), createIndex(int(index), 0));
    }
}

}  // namespace niratan::viewmodels
