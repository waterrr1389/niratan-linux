// SPDX-License-Identifier: GPL-3.0-or-later

#include "views/motion/spring_solver.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace niratan::ui::motion {

namespace {

double natural_frequency(SpringParameters parameters) {
    return 2 * std::numbers::pi / parameters.response;
}

}  // namespace

SpringState advance(SpringState state, double target, SpringParameters parameters, double seconds) {
    if (parameters.response <= 0 || seconds <= 0)
        return state;
    const double omega = natural_frequency(parameters);
    const double zeta = std::max(0.0, parameters.damping_fraction);
    const double d0 = state.position - target;
    const double v0 = state.velocity;
    const double t = seconds;
    double d = 0;
    double v = 0;
    if (zeta < 1) {
        // Underdamped: a decaying oscillation at the damped frequency.
        const double omega_d = omega * std::sqrt(1 - zeta * zeta);
        const double decay = std::exp(-zeta * omega * t);
        const double c = std::cos(omega_d * t);
        const double s = std::sin(omega_d * t);
        const double b = (v0 + zeta * omega * d0) / omega_d;
        d = decay * (d0 * c + b * s);
        v = decay * ((b * omega_d - zeta * omega * d0) * c - (d0 * omega_d + zeta * omega * b) * s);
    } else if (zeta == 1) {
        const double decay = std::exp(-omega * t);
        const double b = v0 + omega * d0;
        d = (d0 + b * t) * decay;
        v = (b - omega * (d0 + b * t)) * decay;
    } else {
        // Overdamped: two real exponentials.
        const double root = std::sqrt(zeta * zeta - 1);
        const double r1 = -omega * (zeta - root);
        const double r2 = -omega * (zeta + root);
        const double c2 = (v0 - r1 * d0) / (r2 - r1);
        const double c1 = d0 - c2;
        const double e1 = std::exp(r1 * t);
        const double e2 = std::exp(r2 * t);
        d = c1 * e1 + c2 * e2;
        v = c1 * r1 * e1 + c2 * r2 * e2;
    }
    return {target + d, v};
}

bool settled(SpringState state, double target, SpringParameters parameters, double tolerance) {
    if (parameters.response <= 0)
        return true;
    return std::abs(state.position - target) < tolerance &&
        std::abs(state.velocity) < tolerance * natural_frequency(parameters);
}

}  // namespace niratan::ui::motion
