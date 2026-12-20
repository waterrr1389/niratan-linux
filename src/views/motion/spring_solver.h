// SPDX-License-Identifier: GPL-3.0-or-later
//
// The closed-form damped spring every interface motion runs on, in the terms
// SwiftUI's Animation.spring(response:dampingFraction:) uses: `response` is
// the period of the undamped oscillation in seconds, `damping_fraction` the
// ratio to critical damping (1 settles without overshoot, below 1 overshoots).
// The unit mass, stiffness (2π / response)² and damping 4π·ζ / response follow
// from them.
//
// advance() is exact for any time step, so a dropped frame never makes the
// spring unstable, and a new target only changes the displacement: position
// and velocity carry over, which is what keeps an interrupted motion smooth.

#pragma once

namespace niratan::ui::motion {

struct SpringParameters {
    double response = 0.35;
    double damping_fraction = 1.0;
};

// The motion presets, named by what they move. Views pick one of these and
// never spell response or damping themselves.
inline constexpr SpringParameters kSnappy{0.25, 0.9};  // controls, press feedback
inline constexpr SpringParameters kSmooth{0.35, 1.0};  // panels, pages, fades
inline constexpr SpringParameters kBouncy{0.4, 0.72};  // pop-ins, toasts, the switch knob
inline constexpr SpringParameters kGentle{0.5, 1.0};   // staggered entrances, charts

struct SpringState {
    double position = 0;
    double velocity = 0;  // units per second
};

// The state `seconds` after `state` for a spring pulling toward `target`.
// A non-positive response or a negative time leaves the state unchanged.
SpringState advance(SpringState state, double target, SpringParameters parameters, double seconds);

// Whether the spring has come to rest at `target`: the displacement is below
// `tolerance` and the velocity below what the spring would gain from that
// displacement in one radian of its period.
bool settled(SpringState state, double target, SpringParameters parameters, double tolerance);

}  // namespace niratan::ui::motion
