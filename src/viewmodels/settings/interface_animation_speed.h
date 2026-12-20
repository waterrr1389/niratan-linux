// SPDX-License-Identifier: GPL-3.0-or-later
//
// The interface animation speed, the Animation Speed slider of the
// Appearance settings: one process-wide source of the setting. The value
// lives in the global settings document under
// interfaceAnimationSpeed (settings::GlobalSettings), so it is not synced and
// not per profile.
//
// speed() reads the stored value on every call, without a cache, so it
// always follows the current data root. save() stores the snapped value and,
// when that differs from the speed before the save, emits changed with it; a
// failed save emits nothing. SettingsViewModel forwards changed as its
// interfaceAnimationSpeedChanged, and ThemeState applies it to the motion
// factor, so every open form and every window follows one edit.

#pragma once

#include <QObject>

#include "services/settings/settings_status.h"

namespace niratan::viewmodels {

class InterfaceAnimationSpeed : public QObject {
    Q_OBJECT

   public:
    static InterfaceAnimationSpeed& shared();

    // The stored speed, 0.5 to 2 in steps of 0.25; 1 when none is stored.
    double speed() const;
    // Saves `speed`, clamped and snapped to the step.
    settings::StoreError save(double speed);

   signals:
    void changed(double speed);

   private:
    InterfaceAnimationSpeed() = default;
};

}  // namespace niratan::viewmodels
