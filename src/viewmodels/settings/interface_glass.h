// SPDX-License-Identifier: GPL-3.0-or-later
//
// The glass of the controls that float over content (the Liquid Glass rows of
// the Appearance settings). The preferences live in the global settings
// document, so they are not synced and not per profile. A change shows at once
// and is saved shortly after the last one, as a drag of the slider makes many;
// a save that fails sets error and keeps the change until the application
// closes.

#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <QtQmlIntegration>

#include "services/settings/global_settings.h"

namespace niratan::viewmodels {

class InterfaceGlass : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // 0 no glass, 1 a flat pane, 2 a drop.
    Q_PROPERTY(int style READ style WRITE setStyle NOTIFY changed)
    // 0 clear to 1 tinted.
    Q_PROPERTY(double tint READ tint WRITE setTint NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

   public:
    explicit InterfaceGlass(QObject* parent = nullptr);
    ~InterfaceGlass() override;

    int style() const;
    void setStyle(int style);
    double tint() const;
    void setTint(double tint);
    QString error() const;

   signals:
    void changed();
    void errorChanged();

   private:
    void apply(const settings::GlassPreferences& preferences);
    settings::StoreError save() const;

    settings::GlassPreferences preferences_;
    QString error_;
    QTimer save_delay_;
};

}  // namespace niratan::viewmodels
