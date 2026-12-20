// SPDX-License-Identifier: GPL-3.0-or-later

#include "views/motion/spring_motion.h"

#include <QtGlobal>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace niratan::ui {

namespace {

// Below this the rest tolerance does not shrink, so a run of tiny span (a
// scale of 0.97) still ends.
constexpr double kMinimumTolerance = 1e-4;
// The rest tolerance as a share of the run's span: 0.3 px of a 300 px slide,
// 0.001 of a full fade.
constexpr double kRelativeTolerance = 1e-3;

// The user's interface animation speed, 1 until set.
double& interface_speed() {
    static double speed = 1;
    return speed;
}

}  // namespace

double motion_scale() {
    static const double env_factor = [] {
        bool ok = false;
        const double value = qEnvironmentVariable("NIRATAN_MOTION_SCALE").toDouble(&ok);
        return ok && value > 0 ? std::clamp(value, 0.1, 50.0) : 1.0;
    }();
    return env_factor / interface_speed();
}

void set_motion_speed(double speed) {
    if (!std::isfinite(speed) || speed <= 0)
        return;
    interface_speed() = std::clamp(speed, 0.5, 2.0);
}

double motion_speed() {
    return interface_speed();
}

namespace motion_detail {

SpringTicker::SpringTicker(SpringMotion* spring) : spring_(spring) {}

void SpringTicker::updateCurrentTime(int msecs) {
    spring_->tick(msecs);
}

}  // namespace motion_detail

SpringMotion::SpringMotion(QObject* parent) : QObject(parent), ticker_(this) {}

SpringMotion::~SpringMotion() {
    ticker_.stop();
}

void SpringMotion::setTarget(const QQmlProperty& property) {
    property_ = property;
}

void SpringMotion::classBegin() {}

void SpringMotion::componentComplete() {
    complete_ = true;
    if (!to_) {
        to_ = read();
        emit toChanged();
    }
    state_ = {*to_, 0};
    write(*to_);
}

qreal SpringMotion::to() const {
    return to_.value_or(0);
}

void SpringMotion::setTo(qreal to) {
    if (to_ && *to_ == to)
        return;
    to_ = to;
    emit toChanged();
    move();
}

void SpringMotion::setPreset(Preset preset) {
    if (preset_ == preset)
        return;
    preset_ = preset;
    emit presetChanged();
}

void SpringMotion::setEnabled(bool enabled) {
    if (enabled_ == enabled)
        return;
    enabled_ = enabled;
    emit enabledChanged();
    if (!enabled_ && running_)
        snap();
}

void SpringMotion::setDelay(int delay) {
    delay = std::max(0, delay);
    if (delay_ == delay)
        return;
    delay_ = delay;
    emit delayChanged();
}

void SpringMotion::reset(qreal from) {
    stop();
    state_ = {from, 0};
    write(from);
    move();
}

void SpringMotion::snap() {
    stop();
    if (!to_)
        return;
    state_ = {*to_, 0};
    write(*to_);
}

void SpringMotion::impulse(qreal velocity) {
    if (!complete_ || !enabled_)
        return;
    if (!running_)
        state_.position = read();
    state_.velocity += velocity;
    emit velocityChanged();
    move();
}

motion::SpringParameters SpringMotion::parameters() const {
    switch (preset_) {
        case Snappy:
            return motion::kSnappy;
        case Bouncy:
            return motion::kBouncy;
        case Gentle:
            return motion::kGentle;
        case Smooth:
            break;
    }
    return motion::kSmooth;
}

void SpringMotion::move() {
    if (!to_)
        return;
    if (!complete_ || !enabled_) {
        snap();
        return;
    }
    const motion::SpringParameters spring = parameters();
    const double omega = 2 * std::numbers::pi / spring.response;
    if (!running_) {
        state_.position = read();
        if (state_.position == *to_ && state_.velocity == 0)
            return;
        pending_delay_ = delay_;
    }
    span_ = std::max(std::abs(state_.position - *to_), std::abs(state_.velocity) / omega);
    if (!running_) {
        last_tick_ = 0;
        setRunning(true);
        ticker_.start();
    }
}

void SpringMotion::tick(int msecs) {
    if (!running_ || !to_)
        return;
    // The delay comes from Theme durations, already scaled, so it counts
    // wall time; only the spring's own time runs slower.
    double elapsed = msecs - last_tick_;
    last_tick_ = msecs;
    if (pending_delay_ > 0) {
        pending_delay_ -= elapsed;
        if (pending_delay_ > 0)
            return;
        elapsed = -pending_delay_;
        pending_delay_ = 0;
    }
    const motion::SpringParameters spring = parameters();
    state_ = motion::advance(state_, *to_, spring, elapsed / motion_scale() / 1000);
    const double tolerance = std::max(kMinimumTolerance, kRelativeTolerance * span_);
    if (motion::settled(state_, *to_, spring, tolerance)) {
        snap();
        emit velocityChanged();
        return;
    }
    write(state_.position);
    emit velocityChanged();
}

void SpringMotion::stop() {
    ticker_.stop();
    state_.velocity = 0;
    pending_delay_ = 0;
    setRunning(false);
}

void SpringMotion::write(double value) {
    if (property_.isValid())
        property_.write(value);
}

double SpringMotion::read() const {
    return property_.isValid() ? property_.read().toDouble() : state_.position;
}

void SpringMotion::setRunning(bool running) {
    if (running_ == running)
        return;
    running_ = running;
    emit runningChanged();
}

}  // namespace niratan::ui
