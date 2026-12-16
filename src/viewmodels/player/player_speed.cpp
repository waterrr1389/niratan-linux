// SPDX-License-Identifier: GPL-3.0-or-later

#include "player_speed.h"

#include "services/player/playback_controls.h"

namespace niratan::viewmodels {

PlayerSpeed::PlayerSpeed(QObject* parent) : QObject(parent) {}

double PlayerSpeed::normalized(double speed) const {
    return player::normalized_speed(speed);
}

QString PlayerSpeed::label(double speed) const {
    return player::speed_label(speed);
}

}  // namespace niratan::viewmodels
