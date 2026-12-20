// SPDX-License-Identifier: GPL-3.0-or-later
//
// The glide mirrors the notch branch of QQuickFlickable::wheelEvent (Qt
// 6.12, qquickflickable.cpp): the same notch test, distance, acceptance and
// movement signals, with the timeline's OutExpo moveBy replaced by a spring
// whose target accumulates. It moves the content through the axis' `move`
// value, as Qt's timeline does, because setContentX/setContentY end the
// movement on every call. Qt's private Flickable API stays in this file.

#include "views/motion/wheel_glide.h"

#include "views/motion/spring_motion.h"
#include "views/motion/spring_solver.h"

#include <QAbstractAnimation>
#include <QCoreApplication>
#include <QEvent>
#include <QGuiApplication>
#include <QPointer>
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
constexpr int kTouchpadScale = 2;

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

// Reaches QWheelEvent's protected pixel delta, which has no setter.
struct WheelAccess : QWheelEvent {
    using QWheelEvent::m_pixelDelta;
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
    motion::SpringState state;
    double target = 0;
    double written = 0;
};

struct Glide {
    QPointer<QQuickFlickable> flickable;
    Axis horizontal;
    Axis vertical;
    // The axes this glide has moved, so its movement ends on those.
    bool moved_horizontal = false;
    bool moved_vertical = false;
};

}  // namespace

class WheelGlide::Glides : public QAbstractAnimation {
   public:
    int duration() const override { return -1; }

    bool handle(QQuickFlickable* flickable, QWheelEvent* event);

   protected:
    void updateCurrentTime(int msecs) override;

   private:
    Glide* find(const QQuickFlickable* flickable);
    // Retargets one axis by `delta` content pixels; false when Qt would
    // leave the event unaccepted for this axis.
    bool retarget(Glide& glide, const AxisView& view, Axis& axis, double delta);
    // Advances one axis; false once it is at rest at its target.
    bool advance(const AxisView& view, Axis& axis, double seconds);
    void yield(std::size_t index);
    void finish(std::size_t index);

    std::vector<Glide> glides_;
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
        for (std::size_t index = 0; index < glides_.size(); ++index)
            if (glides_[index].flickable == flickable) {
                yield(index);
                break;
            }
        return false;
    }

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
        if (moved_outside) {
            yield(index);
            continue;
        }
        bool running = false;
        if (glide.horizontal.active)
            running |= advance(horizontal, glide.horizontal, seconds);
        if (glide.vertical.active)
            running |= advance(vertical, glide.vertical, seconds);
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
    if (event->type() != QEvent::Wheel)
        return false;
    auto* flickable = qobject_cast<QQuickFlickable*>(watched);
    if (!flickable)
        return false;
    auto* wheel = static_cast<QWheelEvent*>(event);
    if (wheel->deviceType() == QInputDevice::DeviceType::TouchPad &&
        wheel->phase() == Qt::ScrollUpdate && flickable->isInteractive() &&
        !(wheel->modifiers() & Qt::ControlModifier) &&
        (wheel != last_update_ || wheel->timestamp() != last_stamp_)) {
        last_update_ = wheel;
        last_stamp_ = wheel->timestamp();
        (wheel->*&WheelAccess::m_pixelDelta) *= kTouchpadScale;
    }
    return glides_->handle(flickable, wheel);
}

void install_wheel_glide(QCoreApplication& app) {
    app.installEventFilter(new WheelGlide(&app));
}

}  // namespace niratan::ui
