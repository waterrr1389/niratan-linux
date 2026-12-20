// SPDX-License-Identifier: GPL-3.0-or-later

#include "services/player/secondary_subtitle_layout.h"

#include <algorithm>
#include <cmath>

namespace niratan::player {
namespace {

double positive_or(double value, double fallback) {
    return std::isfinite(value) && value > 0 ? value : fallback;
}

}  // namespace

double secondary_subtitle_scale(double secondary_size, double sub_font_size,
                                double device_pixel_ratio, double font_height_per_em) {
    const double ratio = positive_or(device_pixel_ratio, 1.0);
    const double height_per_em = positive_or(font_height_per_em, 1.0);
    const double primary = std::max(positive_or(sub_font_size, 1.0), 1.0);
    return secondary_size * ratio * height_per_em / primary;
}

double secondary_subtitle_position(double fraction) {
    const double share = std::isfinite(fraction) ? std::clamp(fraction, 0.0, 1.0) : 0.08;
    return 100.0 * share;
}

}  // namespace niratan::player
