// SPDX-License-Identifier: GPL-3.0-or-later
//
// The SubDL account for its settings page (see services/subdl/subdl_account.h).

#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

#include "viewmodels/settings/key_account_view_model.h"

namespace niratan::viewmodels {

class SubdlAccountViewModel : public KeyAccountViewModel {
    Q_OBJECT
    QML_ELEMENT
    // Where the user makes a key.
    Q_PROPERTY(QString accountUrl READ account_url CONSTANT)
    // Of today, -1 while it is not known.
    Q_PROPERTY(int downloadsLeft READ downloads_left NOTIFY changed)

   public:
    explicit SubdlAccountViewModel(QObject* parent = nullptr);

    QString account_url() const;
    int downloads_left() const;
};

}  // namespace niratan::viewmodels
