// SPDX-License-Identifier: GPL-3.0-or-later
//
// `WheelGlide`: an application event filter that lets a mouse wheel notch on
// any Flickable (ListView, GridView, TableView, Flickable, the flickable of a
// ScrollView) glide to its new position on a spring (motion::kSnappy) instead
// of Qt's fixed 300 ms OutExpo move, so notches arriving mid-motion add up.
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
// - Interactive flickables receive twice the touchpad pixel delta during
//   ScrollUpdate unless Ctrl is held. Qt handles the gesture.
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
// - Frames come from the animation timer, so a test's animation driver
//   applies, and time is divided by motion_scale() read every frame.
// - A flickable destroyed mid-glide is dropped without a write. One filter
//   serves every flickable in every window.

#pragma once

#include <QObject>

#include <memory>
class QCoreApplication;

namespace niratan::ui {

class WheelGlide : public QObject {
    Q_OBJECT

   public:
    explicit WheelGlide(QObject* parent = nullptr);
    ~WheelGlide() override;

    bool eventFilter(QObject* watched, QEvent* event) override;

   private:
    // The running glides, one per flickable, and the timer that drives them;
    // defined in wheel_glide.cpp.
    class Glides;
    std::unique_ptr<Glides> glides_;
    // A nested flickable may pass the same update to its parent.
    const QEvent* last_update_ = nullptr;
    quint64 last_stamp_ = 0;
};

// Creates one WheelGlide parented to `app` and installs it as an event filter
// on the application object.
void install_wheel_glide(QCoreApplication& app);

}  // namespace niratan::ui
