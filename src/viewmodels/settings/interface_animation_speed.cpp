// SPDX-License-Identifier: GPL-3.0-or-later

#include "interface_animation_speed.h"

#include "services/settings/global_settings.h"

namespace niratan::viewmodels {

InterfaceAnimationSpeed& InterfaceAnimationSpeed::shared() {
    static InterfaceAnimationSpeed instance;
    return instance;
}

double InterfaceAnimationSpeed::speed() const {
    return settings::GlobalSettings::at_data_root().interface_animation_speed();
}

settings::StoreError InterfaceAnimationSpeed::save(double speed) {
    settings::GlobalSettings global = settings::GlobalSettings::at_data_root();
    const double before = global.interface_animation_speed();
    const settings::StoreError error = global.save_interface_animation_speed(speed);
    if (error == settings::StoreError::none) {
        const double after = settings::snapped_interface_animation_speed(speed);
        if (after != before) {
            emit changed(after);
        }
    }
    return error;
}

}  // namespace niratan::viewmodels
