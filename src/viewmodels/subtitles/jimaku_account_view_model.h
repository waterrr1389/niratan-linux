// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Jimaku account for its settings page (see services/jimaku/jimaku_account.h).

#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

#include "viewmodels/settings/key_account_view_model.h"

namespace niratan::viewmodels {

class JimakuAccountViewModel : public KeyAccountViewModel {
    Q_OBJECT
    QML_ELEMENT
    // Where the user makes a key.
    Q_PROPERTY(QString accountUrl READ account_url CONSTANT)

   public:
    explicit JimakuAccountViewModel(QObject* parent = nullptr);

    QString account_url() const;
};

}  // namespace niratan::viewmodels
