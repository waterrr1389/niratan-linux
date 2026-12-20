// SPDX-License-Identifier: GPL-3.0-or-later
//
// The glide mirrors the notch branch of QQuickFlickable::wheelEvent (Qt
// 6.12, qquickflickable.cpp): the same notch test, distance, acceptance and
// movement signals, with the timeline's OutExpo moveBy replaced by a spring
// whose target accumulates. It moves the content through the axis' `move`
// value, as Qt's timeline does, because setContentX/setContentY end the
// movement on every call. Qt's private Flickable API stays in this file.
//
// A touchpad swipe stays Qt's pixel-delta drag, fed a scaled copy of each
// frame; momentum after the lift runs as a glide whose axes coast instead
// of springing, and its lift stands in for the part of Qt's ScrollEnd that
// ends the drag but not the movement.

#include "views/motion/wheel_glide.h"

#include "views/motion/spring_motion.h"
#include "views/motion/spring_solver.h"

#include <QAbstractAnimation>
#include <QCoreApplication>
#include <QEvent>
#include <QGuiApplication>
#include <QPointer>
#include <QQuickWindow>
#include <QStyleHints>
#include <QWheelEvent>
#include <QtQuick/private/qquickflickable_p.h>
#include <QtQuick/private/qquickflickable_p_p.h>
#include <QtQuick/private/qquickflickablebehavior_p.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace niratan::ui {

namespace {

constexpr motion::SpringParameters kGlide = motion::kSnappy;
// Below this distance and the matching speed the glide is at rest, in px.
constexpr double kRestTolerance = 0.25;
// A position read back within this of the one written is still the glide's.
constexpr double kOwnPosition = 0.01;

// Touchpad swipes. The content follows the fingers at this multiple of the
// reported pixel delta.
constexpr int kTouchpadScale = 2;
// The speed at the lift is measured over the frames this close before it.
constexpr ulong kSampleWindowMs = 80;
// Slower than this at the lift, in px/s, the fingers had stopped.
constexpr double kMinFlickSpeed = 100;
constexpr double kMaxFlickSpeed = 8000;
// Momentum speed decays as exp(-t / kMomentumDecay); it travels v0 times
// this in total.
constexpr double kMomentumDecay = 0.2;
// Below this speed, in px/s, momentum is at rest.
constexpr double kMomentumRestSpeed = 10;

// Reaches the protected members of QQuickFlickable the wheel path uses. It
// is never instantiated; only its member pointers are taken.
struct FlickableAccess : QQuickFlickable {
    using QQuickFlickable::maxXExtent;
    using QQuickFlickable::maxYExtent;
    using QQuickFlickable::minXExtent;
    using QQuickFlickable::minYExtent;
    using QQuickFlickable::movementEnding;
    using QQuickFlickable::movementStarting;
    using QQuickFlickable::xflick;
    using QQuickFlickable::yflick;
};

void start_movement(QQuickFlickable* flickable) {
    (flickable->*&FlickableAccess::movementStarting)();
}

void end_movement(QQuickFlickable* flickable, bool horizontal, bool vertical) {
    constexpr auto ending =
        static_cast<void (QQuickFlickable::*)(bool, bool)>(&FlickableAccess::movementEnding);
    (flickable->*ending)(horizontal, vertical);
}

// Qt's own test for the angleDelta path of QQuickFlickable::wheelEvent.
bool is_notch(const QWheelEvent* event) {
    const bool touchpad_frame_with_lost_pixel_delta =
        event->deviceType() == QInputDevice::DeviceType::TouchPad && !event->angleDelta().isNull();
    return event->source() == Qt::MouseEventNotSynthesized || event->phase() == Qt::NoScrollPhase ||
        (event->pixelDelta().isNull() && !touchpad_frame_with_lost_pixel_delta);
}

// One axis of a flickable as content positions (contentX or contentY), which
// are the negated `move` values Qt's extents are given in.
struct AxisView {
    QQuickFlickable* flickable;
    bool vertical;

    QQuickFlickablePrivate::AxisData& data() const {
        QQuickFlickablePrivate* d = QQuickFlickablePrivate::get(flickable);
        return vertical ? d->vData : d->hData;
    }
    bool flicks() const {
        return vertical ? (flickable->*&FlickableAccess::yflick)()
                        : (flickable->*&FlickableAccess::xflick)();
    }
    double position() const { return vertical ? flickable->contentY() : flickable->contentX(); }
    // The first content position; the same extents StopAtBounds uses.
    double start() const {
        return -(vertical ? (flickable->*&FlickableAccess::minYExtent)()
                          : (flickable->*&FlickableAccess::minXExtent)());
    }
    // The last content position, never before the first.
    double end() const {
        const double last = -(vertical ? (flickable->*&FlickableAccess::maxYExtent)()
                                       : (flickable->*&FlickableAccess::maxXExtent)());
        return std::max(start(), last);
    }
    double clamp(double value) const { return std::clamp(value, start(), end()); }
    void write(double value) const { data().move.setValue(-value); }
};

struct Axis {
    bool active = false;
    // Position and velocity; while coasting, the position is not clamped.
    motion::SpringState state;
    double target = 0;
    double written = 0;
};

struct Glide {
    QPointer<QQuickFlickable> flickable;
    // Coasting after a touchpad lift rather than springing to a target.
    bool momentum = false;
    Axis horizontal;
    Axis vertical;
    // The axes this glide has moved, so its movement ends on those.
    bool moved_horizontal = false;
    bool moved_vertical = false;
};

// One touchpad frame as the change of content position it asks for.
struct Sample {
    ulong stamp = 0;
    QPointF moved;
};

// The touchpad swipe a flickable receives.
struct Swipe {
    QPointer<QQuickFlickable> flickable;
    // The timestamp of its ScrollBegin.
    ulong begun = 0;
    std::vector<Sample> samples;
    // The coasting speed a frame of this swipe interrupted, in px/s.
    QPointF carry;
};

// Whether a wheel event is a touchpad frame Qt drags `flickable` with.
bool follows_fingers(QQuickFlickable* flickable, QWheelEvent* event) {
    return event->deviceType() == QInputDevice::DeviceType::TouchPad &&
        flickable->isInteractive() && !(event->modifiers() & Qt::ControlModifier) &&
        QQuickFlickablePrivate::get(flickable)->wantsPointerEvent(event);
}

// `velocity` scaled down to at most kMaxFlickSpeed.
QPointF capped(QPointF velocity) {
    const double speed = std::hypot(velocity.x(), velocity.y());
    return speed > kMaxFlickSpeed ? velocity * (kMaxFlickSpeed / speed) : velocity;
}

}  // namespace

class WheelGlide::Glides : public QAbstractAnimation {
   public:
    int duration() const override { return -1; }

    bool handle(QQuickFlickable* flickable, QWheelEvent* event);

    // A touchpad swipe over `flickable` begins at `stamp`.
    void begin_swipe(QQuickFlickable* flickable, ulong stamp);
    // A touchpad frame reaches `flickable`: its glide yields, and coasting
    // left there is kept for the swipe's lift.
    void interrupt(QQuickFlickable* flickable);
    // Records one frame of the swipe Qt drags `flickable` with.
    void sample(QQuickFlickable* flickable, const QWheelEvent* event);
    // The fingers lift: true when momentum took the ScrollEnd from Qt.
    bool lift(QQuickFlickable* flickable, QWheelEvent* event);
    // A mouse button is pressed in `window`: coasting there stops.
    void press(const QObject* window);

   protected:
    void updateCurrentTime(int msecs) override;

   private:
    Glide* find(const QQuickFlickable* flickable);
    // Retargets one axis by `delta` content pixels; false when Qt would
    // leave the event unaccepted for this axis.
    bool retarget(Glide& glide, const AxisView& view, Axis& axis, double delta);
    // Advances one axis; false once it is at rest at its target.
    bool advance(const AxisView& view, Axis& axis, double seconds);
    // Advances one coasting axis; false once it rests or reached a bound.
    bool coast(const AxisView& view, Axis& axis, double seconds);
    // The content velocity at the lift at `stamp`, or null when it is no flick.
    QPointF flick_velocity(const Swipe& swipe, ulong stamp) const;
    Swipe& swipe(QQuickFlickable* flickable);
    std::ptrdiff_t index_of(const QQuickFlickable* flickable) const;
    void yield(std::size_t index);
    void finish(std::size_t index);

    std::vector<Glide> glides_;
    std::vector<Swipe> swipes_;
    int last_tick_ = 0;
};

Glide* WheelGlide::Glides::find(const QQuickFlickable* flickable) {
    for (Glide& glide : glides_)
        if (glide.flickable == flickable)
            return &glide;
    return nullptr;
}

bool WheelGlide::Glides::handle(QQuickFlickable* flickable, QWheelEvent* event) {
    QQuickFlickablePrivate* d = QQuickFlickablePrivate::get(flickable);
    const bool phase_moves =
        event->phase() == Qt::NoScrollPhase || event->phase() == Qt::ScrollUpdate;
    const AxisView horizontal{flickable, false};
    const AxisView vertical{flickable, true};
    const int x_delta = event->angleDelta().x();
    const int y_delta = event->angleDelta().y();
    const bool x_moves = horizontal.flicks() && x_delta != 0;
    const bool y_moves = vertical.flicks() && y_delta != 0;
    const bool glides = flickable->isInteractive() && !(event->modifiers() & Qt::ControlModifier) &&
        phase_moves && is_notch(event) && d->wantsPointerEvent(event) &&
        d->wheelDeceleration > _q_MaximumWheelDeceleration && (x_moves || y_moves);
    if (!glides) {
        // A notch along no axis the flickable scrolls is ignored by Qt too.
        if (is_notch(event) && phase_moves && !x_moves && !y_moves)
            return false;
        // Whatever else reaches a gliding flickable is Qt's: the glide gives
        // the content up where it is.
        if (const std::ptrdiff_t index = index_of(flickable); index >= 0)
            yield(std::size_t(index));
        return false;
    }

    // A notch ends coasting where it is and glides on from there.
    if (const std::ptrdiff_t index = index_of(flickable);
        index >= 0 && glides_[std::size_t(index)].momentum)
        yield(std::size_t(index));
    if (!find(flickable)) {
        Glide fresh;
        fresh.flickable = flickable;
        glides_.push_back(fresh);
    }
    Glide& glide = *find(flickable);
    // Qt's QQuickFlickable::wheelEvent: one notch of 120 moves
    // wheelScrollLines * 24 px.
    const double step = QGuiApplication::styleHints()->wheelScrollLines() * 24.0;
    bool accepted = false;
    if (y_moves)
        accepted |= retarget(glide, vertical, glide.vertical, -y_delta / 120.0 * step);
    if (x_moves)
        accepted |= retarget(glide, horizontal, glide.horizontal, -x_delta / 120.0 * step);
    event->setAccepted(accepted);

    if (!glide.horizontal.active && !glide.vertical.active) {
        // Every axis that was asked to move already sat at its bound.
        for (std::size_t index = 0; index < glides_.size(); ++index)
            if (&glides_[index] == &glide) {
                glides_.erase(glides_.begin() + std::ptrdiff_t(index));
                break;
            }
    } else if (state() != Running) {
        last_tick_ = 0;
        start();
    }
    return true;
}

std::ptrdiff_t WheelGlide::Glides::index_of(const QQuickFlickable* flickable) const {
    for (std::size_t index = 0; index < glides_.size(); ++index)
        if (glides_[index].flickable == flickable)
            return std::ptrdiff_t(index);
    return -1;
}

Swipe& WheelGlide::Glides::swipe(QQuickFlickable* flickable) {
    std::erase_if(swipes_, [](const Swipe& swipe) { return !swipe.flickable; });
    for (Swipe& swipe : swipes_)
        if (swipe.flickable == flickable)
            return swipe;
    swipes_.push_back({flickable, 0, {}, {}});
    return swipes_.back();
}

void WheelGlide::Glides::begin_swipe(QQuickFlickable* flickable, ulong stamp) {
    Swipe& begun = swipe(flickable);
    // The window delivers a ScrollBegin nothing accepted a second time,
    // which must keep what the first one took over from coasting.
    if (begun.begun != stamp) {
        begun.begun = stamp;
        begun.samples.clear();
        begun.carry = {};
    }
    interrupt(flickable);
}

void WheelGlide::Glides::interrupt(QQuickFlickable* flickable) {
    const std::ptrdiff_t index = index_of(flickable);
    if (index < 0)
        return;
    const Glide& glide = glides_[std::size_t(index)];
    if (glide.momentum)
        swipe(flickable).carry =
            QPointF(glide.horizontal.active ? glide.horizontal.state.velocity : 0,
                    glide.vertical.active ? glide.vertical.state.velocity : 0);
    yield(std::size_t(index));
}

void WheelGlide::Glides::sample(QQuickFlickable* flickable, const QWheelEvent* event) {
    Swipe& current = swipe(flickable);
    const ulong stamp = event->timestamp();
    std::erase_if(current.samples, [stamp](const Sample& sample) {
        return sample.stamp > stamp || stamp - sample.stamp > kSampleWindowMs;
    });
    // A frame delivered twice is one frame.
    if (!current.samples.empty() && current.samples.back().stamp == stamp)
        return;
    // Qt drags the content against the pixel delta.
    current.samples.push_back({stamp, -QPointF(event->pixelDelta()) * kTouchpadScale});
}

QPointF WheelGlide::Glides::flick_velocity(const Swipe& swipe, ulong stamp) const {
    std::vector<Sample> recent;
    for (const Sample& sample : swipe.samples)
        if (sample.stamp <= stamp && stamp - sample.stamp <= kSampleWindowMs)
            recent.push_back(sample);
    if (recent.size() < 2 || recent.back().stamp == recent.front().stamp)
        return {};
    // The first frame's move happened before the measured span began.
    QPointF moved;
    for (std::size_t index = 1; index < recent.size(); ++index)
        moved += recent[index].moved;
    const double seconds = (recent.back().stamp - recent.front().stamp) / 1000.0;
    QPointF velocity = moved / seconds;
    if (!AxisView{swipe.flickable, false}.flicks())
        velocity.setX(0);
    if (!AxisView{swipe.flickable, true}.flicks())
        velocity.setY(0);
    if (std::hypot(velocity.x(), velocity.y()) < kMinFlickSpeed)
        return {};
    velocity = capped(velocity);
    // Coasting the swipe interrupted adds to it along an axis it keeps to.
    if (swipe.carry.x() * velocity.x() > 0)
        velocity.rx() += swipe.carry.x();
    if (swipe.carry.y() * velocity.y() > 0)
        velocity.ry() += swipe.carry.y();
    return capped(velocity);
}

bool WheelGlide::Glides::lift(QQuickFlickable* flickable, QWheelEvent* event) {
    // Coasting ends on a new frame, so a ScrollEnd reaching a coasting
    // flickable is the lift that started it, delivered by the window a
    // second time because nothing accepted it.
    if (const std::ptrdiff_t index = index_of(flickable);
        index >= 0 && glides_[std::size_t(index)].momentum) {
        event->setAccepted(false);
        return true;
    }
    const Swipe lifted = swipe(flickable);
    std::erase_if(swipes_,
                  [flickable](const Swipe& swipe) { return swipe.flickable == flickable; });
    if (!flickable->isMoving())
        return false;
    const QPointF velocity = flick_velocity(lifted, event->timestamp());

    Glide glide;
    glide.flickable = flickable;
    glide.momentum = true;
    // As Qt's ScrollEnd, the movement ends on both axes.
    glide.moved_horizontal = true;
    glide.moved_vertical = true;
    QQuickFlickablePrivate* d = QQuickFlickablePrivate::get(flickable);
    const auto prepare = [d](const AxisView& view, Axis& axis, double speed) {
        // An axis already at the bound it heads for has nowhere to coast.
        if (std::abs(speed) < kMomentumRestSpeed || (speed > 0 && view.position() >= view.end()) ||
            (speed < 0 && view.position() <= view.start()))
            return;
        axis.active = true;
        axis.state = {view.position(), speed};
        axis.written = view.position();
        d->resetTimeline(view.data());
    };
    prepare(AxisView{flickable, false}, glide.horizontal, velocity.x());
    prepare(AxisView{flickable, true}, glide.vertical, velocity.y());
    if (!glide.horizontal.active && !glide.vertical.active)
        return false;

    // Qt's ScrollEnd up to its returnToBounds and movementEnding, which wait
    // for the momentum's end. Qt leaves ScrollEnd unaccepted.
    d->pressed = false;
    d->scrollingPhase = false;
    d->draggingEnding();
    d->lastPosTime = -1;
    d->stealGrab = false;
    d->moveReason = QQuickFlickablePrivate::Mouse;
    event->setAccepted(false);

    if (const std::ptrdiff_t index = index_of(flickable); index >= 0)
        glides_.erase(glides_.begin() + index);
    glides_.push_back(glide);
    if (state() != Running) {
        last_tick_ = 0;
        start();
    }
    return true;
}

void WheelGlide::Glides::press(const QObject* window) {
    std::size_t index = 0;
    while (index < glides_.size()) {
        const Glide& glide = glides_[index];
        if (glide.momentum && glide.flickable && glide.flickable->window() == window)
            yield(index);
        else
            ++index;
    }
}

bool WheelGlide::Glides::retarget(Glide& glide, const AxisView& view, Axis& axis, double delta) {
    QQuickFlickablePrivate* d = QQuickFlickablePrivate::get(view.flickable);
    const double from = axis.active ? axis.target : view.position();
    // At the bound in this direction the notch belongs to the items beneath.
    if ((delta > 0 && from >= view.end()) || (delta < 0 && from <= view.start()))
        return false;
    const double target = view.clamp(from + delta);
    const bool clamped = target != from + delta;

    if (!axis.active) {
        axis.active = true;
        axis.state = {view.position(), 0};
        axis.written = view.position();
    }
    axis.target = target;

    d->moveReason = QQuickFlickablePrivate::Mouse;
    d->resetTimeline(view.data());
    if (view.vertical) {
        d->vMoved = true;
        glide.moved_vertical = true;
    } else {
        d->hMoved = true;
        glide.moved_horizontal = true;
    }
    start_movement(view.flickable);
    return !(clamped && view.flickable->boundsBehavior() == QQuickFlickable::StopAtBounds);
}

bool WheelGlide::Glides::advance(const AxisView& view, Axis& axis, double seconds) {
    const double before = axis.target - axis.state.position;
    axis.state = motion::advance(axis.state, axis.target, kGlide, seconds);
    const double after = axis.target - axis.state.position;
    // A wheel never springs back: crossing the target is arriving.
    const bool arrived = motion::settled(axis.state, axis.target, kGlide, kRestTolerance) ||
        (before > 0) != (after > 0) || after == 0;
    const double position = view.clamp(arrived ? axis.target : axis.state.position);
    view.write(position);
    axis.written = view.position();
    if (arrived)
        axis.active = false;
    return !arrived;
}

bool WheelGlide::Glides::coast(const AxisView& view, Axis& axis, double seconds) {
    const double decay = std::exp(-seconds / kMomentumDecay);
    axis.state.position += axis.state.velocity * kMomentumDecay * (1 - decay);
    axis.state.velocity *= decay;
    const bool rests = std::abs(axis.state.velocity) < kMomentumRestSpeed;
    // It rests on the next whole pixel ahead, so Qt's fixup, which rounds a
    // fractional position, never moves the content back.
    if (rests)
        axis.state.position = axis.state.velocity > 0 ? std::ceil(axis.state.position)
                                                      : std::floor(axis.state.position);
    const double position = view.clamp(axis.state.position);
    view.write(position);
    axis.written = view.position();
    const bool stopped = position != axis.state.position || rests;
    if (stopped)
        axis.active = false;
    return !stopped;
}

void WheelGlide::Glides::updateCurrentTime(int msecs) {
    const double seconds = (msecs - last_tick_) / motion_scale() / 1000;
    last_tick_ = msecs;
    std::size_t index = 0;
    while (index < glides_.size()) {
        Glide& glide = glides_[index];
        QQuickFlickable* flickable = glide.flickable;
        if (!flickable) {
            glides_.erase(glides_.begin() + std::ptrdiff_t(index));
            continue;
        }
        const AxisView horizontal{flickable, false};
        const AxisView vertical{flickable, true};
        const bool moved_outside =
            (glide.horizontal.active &&
             std::abs(horizontal.position() - glide.horizontal.written) > kOwnPosition) ||
            (glide.vertical.active &&
             std::abs(vertical.position() - glide.vertical.written) > kOwnPosition);
        const bool coasting_stopped =
            glide.momentum && (!flickable->isInteractive() || !flickable->isVisible());
        if (moved_outside || coasting_stopped) {
            yield(index);
            continue;
        }
        const auto step = [this, &glide, seconds](const AxisView& view, Axis& axis) {
            return glide.momentum ? coast(view, axis, seconds) : advance(view, axis, seconds);
        };
        bool running = false;
        if (glide.horizontal.active)
            running |= step(horizontal, glide.horizontal);
        if (glide.vertical.active)
            running |= step(vertical, glide.vertical);
        if (running) {
            ++index;
            continue;
        }
        finish(index);
    }
    if (glides_.empty())
        stop();
}

void WheelGlide::Glides::yield(std::size_t index) {
    const Glide glide = glides_[index];
    glides_.erase(glides_.begin() + std::ptrdiff_t(index));
    QQuickFlickable* flickable = glide.flickable;
    if (!flickable)
        return;
    // As setContentX/setContentY would: the movement ends where it is.
    if (flickable->isMoving() && !QQuickFlickablePrivate::get(flickable)->timeline.isActive())
        end_movement(flickable, glide.moved_horizontal, glide.moved_vertical);
}

void WheelGlide::Glides::finish(std::size_t index) {
    const Glide glide = glides_[index];
    glides_.erase(glides_.begin() + std::ptrdiff_t(index));
    QQuickFlickable* flickable = glide.flickable;
    QQuickFlickablePrivate* d = QQuickFlickablePrivate::get(flickable);
    // Qt's wheel move ends in the fixup callback, so a snapping view snaps;
    // its movement then ends when that fixup's timeline completes.
    d->moveReason = QQuickFlickablePrivate::Mouse;
    flickable->returnToBounds();
    if (!d->timeline.isActive())
        end_movement(flickable, glide.moved_horizontal, glide.moved_vertical);
}

WheelGlide::WheelGlide(QObject* parent) : QObject(parent), glides_(std::make_unique<Glides>()) {}

WheelGlide::~WheelGlide() = default;

bool WheelGlide::eventFilter(QObject* watched, QEvent* event) {
    if (event == scaled_)
        return false;
    if (event->type() == QEvent::MouseButtonPress) {
        if (watched->isWindowType())
            glides_->press(watched);
        return false;
    }
    if (event->type() != QEvent::Wheel)
        return false;
    auto* flickable = qobject_cast<QQuickFlickable*>(watched);
    if (!flickable)
        return false;
    auto* wheel = static_cast<QWheelEvent*>(event);
    if (!follows_fingers(flickable, wheel))
        return glides_->handle(flickable, wheel);
    switch (wheel->phase()) {
        case Qt::ScrollBegin:
            glides_->begin_swipe(flickable, wheel->timestamp());
            return false;
        case Qt::ScrollUpdate:
            glides_->interrupt(flickable);
            if (is_notch(wheel))
                return glides_->handle(flickable, wheel);
            glides_->sample(flickable, wheel);
            deliver_scaled(flickable, wheel);
            return true;
        case Qt::ScrollEnd:
            return glides_->lift(flickable, wheel) || glides_->handle(flickable, wheel);
        default:
            return glides_->handle(flickable, wheel);
    }
}

void WheelGlide::deliver_scaled(QQuickFlickable* flickable, QWheelEvent* wheel) {
    QWheelEvent scaled(wheel->position(), wheel->globalPosition(),
                       wheel->pixelDelta() * kTouchpadScale, wheel->angleDelta(), wheel->buttons(),
                       wheel->modifiers(), wheel->phase(), wheel->inverted(), wheel->source(),
                       wheel->pointingDevice());
    scaled.setTimestamp(wheel->timestamp());
    scaled.setAccepted(wheel->isAccepted());
    const QEvent* outer = scaled_;
    scaled_ = &scaled;
    QCoreApplication::sendEvent(flickable, &scaled);
    scaled_ = outer;
    wheel->setAccepted(scaled.isAccepted());
}

void install_wheel_glide(QCoreApplication& app) {
    app.installEventFilter(new WheelGlide(&app));
}

}  // namespace niratan::ui
