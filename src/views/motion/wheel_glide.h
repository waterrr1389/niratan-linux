// SPDX-License-Identifier: GPL-3.0-or-later
//
// `WheelGlide`: an application event filter that lets a mouse wheel notch on
// any Flickable (ListView, GridView, TableView, Flickable, the flickable of a
// ScrollView) glide to its new position on a spring (motion::kSnappy) instead
// of Qt's fixed 300 ms OutExpo move, so notches arriving mid-motion add up,
// and lets a touchpad swipe coast on after the fingers lift.
//
//     install_wheel_glide(app);  // once, in main()
//
// Rules a caller relies on:
// - The spring acts only on a wheel event sent to an item that inherits
//   QQuickFlickable, when the flickable is interactive, Ctrl is not held and
//   the event is a notch by Qt's own test in QQuickFlickable::wheelEvent (not
//   synthesized, or NoScrollPhase, or no pixelDelta outside a touchpad
//   frame), in phase NoScrollPhase or ScrollUpdate, while Qt's wheel
//   deceleration selects its moveBy path (the default).
//   Items above the flickable that take the wheel (a MouseArea, a
//   WheelHandler, a slider) still get it first.
// - The distance per notch is Qt's: wheelScrollLines * 24 px per 120 units
//   of angleDelta, reading QStyleHints::wheelScrollLines() at each event.
// - The target is the previous target while a glide runs on that axis, else
//   the current position, plus the distance, clamped to the content bounds
//   (margins, origin, header and footer included) whatever the bounds
//   behaviour; every frame is clamped to the bounds as they are then, and at
//   rest the position is exactly the target.
// - Acceptance follows Qt's rule judged from the target: the event is left
//   unaccepted, so it reaches the items beneath (an outer list), when the
//   target already sits at the bound in that direction, or under
//   StopAtBounds when the notch had to be clamped; otherwise it is accepted.
// - Movement signals as Qt's wheel gives them: the first notch sets `moving`
//   and emits movementStarted before the filter returns, `movementEnded`
//   comes once when the glide is over, `flicking` stays false; at the end the
//   flickable's fixup runs (returnToBounds), so a snapping view snaps.
// - The glide yields, keeping the content where it is and ending the
//   movement, when the position changes from outside between two frames
//   (keys, a scroll bar, a drag, positionViewAtIndex) or a wheel event the
//   glide leaves to Qt reaches the flickable, except a notch along an axis it
//   does not scroll. A press does not stop it.
// - A touchpad frame on Qt's pixel-delta path to an interactive flickable,
//   Ctrl not held, reaches Qt as a separate event with twice the pixel delta,
//   so the content follows the fingers at twice their distance; Qt drags,
//   accepts and passes it on as usual, and the event the window delivers to
//   other items keeps the delta the touchpad reported.
// - At ScrollEnd the content speed is taken from that flickable's frames in
//   the last 80 ms before it. With two frames or more and at least 100 px/s
//   (at most 8000), while Qt is moving the flickable, the content coasts on
//   the axes it flicks along, its speed decaying as exp(-t / 0.2 s), until
//   it is slower than 10 px/s or reaches the first or last content position,
//   where it stops without overshoot and without moving a parent flickable.
//   It is one movement with the swipe: `moving` stays true, `dragging`
//   ends at the lift, and it finishes as a glide does.
// - Coasting stops where the content is on a new touchpad frame to that
//   flickable, a notch (whose glide starts from there), a mouse button press
//   in its window, a position change from outside, or the flickable turning
//   non-interactive or invisible. A swipe begun while it coasted that lifts
//   in the same direction on an axis adds the speed left at that moment.
// - Frames come from the animation timer, so a test's animation driver
//   applies, and time is divided by motion_scale() read every frame.
// - A flickable destroyed mid-glide is dropped without a write. One filter
//   serves every flickable in every window.

#pragma once

#include <QObject>

#include <memory>
class QCoreApplication;
class QQuickFlickable;
class QWheelEvent;

namespace niratan::ui {

class WheelGlide : public QObject {
    Q_OBJECT

   public:
    explicit WheelGlide(QObject* parent = nullptr);
    ~WheelGlide() override;

    bool eventFilter(QObject* watched, QEvent* event) override;

   private:
    // Sends `flickable` a copy of `wheel` with the scaled pixel delta and
    // gives `wheel` the copy's acceptance.
    void deliver_scaled(QQuickFlickable* flickable, QWheelEvent* wheel);

    // The running glides, one per flickable, and the timer that drives them;
    // defined in wheel_glide.cpp.
    class Glides;
    std::unique_ptr<Glides> glides_;
    // The scaled copy on its way to Qt, which the filter lets through.
    const QEvent* scaled_ = nullptr;
};

// Creates one WheelGlide parented to `app` and installs it as an event filter
// on the application object.
void install_wheel_glide(QCoreApplication& app);

}  // namespace niratan::ui
