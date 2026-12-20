// SPDX-License-Identifier: GPL-3.0-or-later
//
// `Spring`: a property value source that moves a real property toward `to`
// on a damped spring (spring_solver.h), for motion that is interrupted and
// reversed while it runs (hover, press, open and close, drag).
//
//     x: 0
//     Spring on x { to: panel.open ? 0 : -panel.width; preset: Spring.Smooth }
//
// Unlike a Behavior with a NumberAnimation, a new `to` keeps the current
// position and velocity, so reversing halfway turns around smoothly instead
// of stopping dead and starting again with a fixed duration.
//
// Rules a caller relies on:
// - The spring owns its property: give the property no binding of its own,
//   only an initial value (or none).
// - Until the component completes, and whenever `enabled` is false, a new
//   `to` is written at once. A spring created with its `to` therefore starts
//   at rest there; a page that loads never animates in from 0 by accident.
// - Without a `to`, the property's value when the component completes becomes
//   `to`.
// - Starting from rest, the spring reads the property first, so a value
//   written from elsewhere meanwhile is where the motion begins.
// - `delay` (ms of wall time, so a scaled Theme duration) holds a motion that
//   starts from rest, for staggered entrances; a retarget while moving is
//   never delayed.
// - reset(from) puts the property at `from` with no velocity and springs to
//   `to` (an entrance); snap() ends the motion at `to`; impulse(velocity)
//   adds velocity in units per second (a flick or a bump).
// - The motion factor, NIRATAN_MOTION_SCALE (0.1 to 50, read once) divided by
//   the user's interface animation speed (0.5 to 2, set at run time), scales
//   every spring and every Theme duration together; a speed change applies to
//   running springs from their next frame.

#pragma once

#include "views/motion/spring_solver.h"

#include <QAbstractAnimation>
#include <QObject>
#include <QQmlParserStatus>
#include <QQmlProperty>
#include <QQmlPropertyValueSource>
#include <QtQml/qqmlregistration.h>

#include <optional>

namespace niratan::ui {

// The motion factor: NIRATAN_MOTION_SCALE (0.1 to 50, read once; 1 when unset
// or invalid) divided by the user's interface animation speed (0.5 to 2, set
// at run time).
double motion_scale();

// Sets the interface animation speed, clamped to 0.5..2; a non-finite or
// non-positive value leaves it unchanged. GUI thread only; emits nothing.
void set_motion_speed(double speed);
// The current interface animation speed, 1 until set.
double motion_speed();

class SpringMotion;

namespace motion_detail {

// Drives a spring from the animation timer, frame by frame, without end
// until the spring stops it.
class SpringTicker : public QAbstractAnimation {
   public:
    explicit SpringTicker(SpringMotion* spring);
    int duration() const override { return -1; }

   protected:
    void updateCurrentTime(int msecs) override;

   private:
    SpringMotion* spring_;
};

}  // namespace motion_detail

class SpringMotion : public QObject, public QQmlPropertyValueSource, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlPropertyValueSource QQmlParserStatus)
    QML_NAMED_ELEMENT(Spring)
    Q_PROPERTY(qreal to READ to WRITE setTo NOTIFY toChanged)
    Q_PROPERTY(Preset preset READ preset WRITE setPreset NOTIFY presetChanged)
    Q_PROPERTY(bool enabled READ isEnabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(int delay READ delay WRITE setDelay NOTIFY delayChanged)
    Q_PROPERTY(bool running READ isRunning NOTIFY runningChanged)
    Q_PROPERTY(qreal velocity READ velocity NOTIFY velocityChanged)

   public:
    enum Preset {
        Snappy,  // controls, press feedback
        Smooth,  // panels, pages, fades
        Bouncy,  // pop-ins, toasts, the switch knob
        Gentle,  // staggered entrances, charts
    };
    Q_ENUM(Preset)

    explicit SpringMotion(QObject* parent = nullptr);
    ~SpringMotion() override;

    void setTarget(const QQmlProperty& property) override;
    void classBegin() override;
    void componentComplete() override;

    qreal to() const;
    void setTo(qreal to);
    Preset preset() const { return preset_; }
    void setPreset(Preset preset);
    bool isEnabled() const { return enabled_; }
    void setEnabled(bool enabled);
    int delay() const { return delay_; }
    void setDelay(int delay);
    bool isRunning() const { return running_; }
    qreal velocity() const { return state_.velocity; }

    Q_INVOKABLE void reset(qreal from);
    Q_INVOKABLE void snap();
    Q_INVOKABLE void impulse(qreal velocity);

   signals:
    void toChanged();
    void presetChanged();
    void enabledChanged();
    void delayChanged();
    void runningChanged();
    void velocityChanged();

   private:
    friend class motion_detail::SpringTicker;

    motion::SpringParameters parameters() const;
    void tick(int msecs);
    // Starts or retargets the motion toward to_, from rest or in flight.
    void move();
    void stop();
    void write(double value);
    double read() const;
    void setRunning(bool running);

    QQmlProperty property_;
    motion_detail::SpringTicker ticker_;
    motion::SpringState state_;
    std::optional<double> to_;
    Preset preset_ = Smooth;
    bool enabled_ = true;
    bool complete_ = false;
    bool running_ = false;
    int delay_ = 0;
    // The ticker's time at the last frame and how much of the delay is still
    // to wait, in wall milliseconds.
    int last_tick_ = 0;
    double pending_delay_ = 0;
    // Displacement scale of the current run, which sets the rest tolerance.
    double span_ = 0;
};

}  // namespace niratan::ui
