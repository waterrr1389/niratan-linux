// SPDX-License-Identifier: GPL-3.0-or-later
//
// WheelGlide (src/views/motion/wheel_glide.h) outliving the view it moves:
// deleting the window mid-glide or mid-momentum leaves nothing that touches
// the destroyed list.

#include "views/motion/wheel_glide.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QPointer>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>
#include <QWheelEvent>

#include <functional>
#include <memory>

class WheelGlideTest : public QObject {
    Q_OBJECT

   private slots:
    void deleting_the_view_mid_glide_is_safe();

    void deleting_the_view_mid_momentum_is_safe();
};

namespace {

// A ListView named "list" filling the window: 100 delegates 40 px high in a
// 400 px viewport, content 4000, end 3600.
const QByteArray kList = "ListView {\n objectName: \"list\"\n anchors.fill: parent\n model: 100\n"
                         " delegate: Item { width: 400; height: 40 }\n}\n";

constexpr int kTimeout = 5000;

// A window of 400 x 400 from `body`.
struct Scene {
    QQmlEngine engine;
    std::unique_ptr<QQuickWindow> window;

    QQuickItem* list() const {
        return window ? window->findChild<QQuickItem*>(QStringLiteral("list")) : nullptr;
    }
};

std::unique_ptr<Scene> make_scene(const QByteArray& body) {
    auto scene = std::make_unique<Scene>();
    QQmlComponent component(&scene->engine);
    component.setData("import QtQuick\nWindow {\n width: 400\n height: 400\n visible: true\n" +
                          body + "\n}\n",
                      QUrl());
    scene->window.reset(qobject_cast<QQuickWindow*>(component.create()));
    if (!scene->window) {
        qWarning() << component.errors();
        return nullptr;
    }
    if (!QTest::qWaitForWindowExposed(scene->window.get()))
        return nullptr;
    return scene;
}

double number(const QObject* object, const char* name) {
    return object->property(name).toDouble();
}

// Processes events in small steps until `done` holds; false on timeout.
bool wait_until(const std::function<bool()>& done, int timeout = kTimeout) {
    QElapsedTimer clock;
    clock.start();
    while (!done()) {
        if (clock.elapsed() > timeout)
            return false;
        QTest::qWait(4);
    }
    return true;
}

// Event timestamps in ms, `step` after the previous one.
ulong next_stamp(ulong step = 120) {
    static ulong stamp = 100000;
    return stamp += step;
}

QPointF centre_of(const QQuickItem* item) {
    return item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
}

// Sends one wheel notch down to the window over `item`.
void notch_down(const Scene& scene, const QQuickItem* item) {
    QQuickWindow* window = scene.window.get();
    const QPointF at = centre_of(item);
    QWheelEvent event(at, window->mapToGlobal(at), QPoint(), QPoint(0, -120), Qt::NoButton,
                      Qt::NoModifier, Qt::NoScrollPhase, false);
    event.setTimestamp(next_stamp());
    QCoreApplication::sendEvent(window, &event);
}

const QPointingDevice* touchpad() {
    static const QPointingDevice device(
        QStringLiteral("test touchpad"), 4711, QInputDevice::DeviceType::TouchPad,
        QPointingDevice::PointerType::Finger,
        QInputDevice::Capability::Position | QInputDevice::Capability::Scroll |
            QInputDevice::Capability::PixelScroll,
        2, 0);
    return &device;
}

// Sends one touchpad frame to the window over `item`. On Wayland the begin
// and end of a swipe, which nothing accepts, reach the item twice; so do
// they here.
void touchpad_event(QQuickWindow* window, const QQuickItem* item, Qt::ScrollPhase phase,
                    QPoint pixel, ulong stamp = next_stamp()) {
    const QPointF at = centre_of(item);
    QWheelEvent event(at, window->mapToGlobal(at), pixel, pixel, Qt::NoButton, Qt::NoModifier,
                      phase, false, Qt::MouseEventSynthesizedBySystem, touchpad());
    event.setTimestamp(stamp);
    QCoreApplication::sendEvent(window, &event);
    if (!event.isAccepted() && (phase == Qt::ScrollBegin || phase == Qt::ScrollEnd))
        QCoreApplication::sendEvent(window, &event);
}

// A touchpad gesture: `updates` frames of `pixel`, `spacing` ms apart, the
// fingers lifting `lift` ms after the last one.
struct Swipe {
    QPoint pixel{0, -20};
    int updates = 6;
    ulong spacing = 10;
    ulong lift = 10;
};

// Sends `swipe` over `item` up to its last update; returns its contentY then.
double swipe_updates(QQuickWindow* window, QQuickItem* item, const Swipe& swipe) {
    touchpad_event(window, item, Qt::ScrollBegin, QPoint(), next_stamp(1000));
    for (int update = 0; update < swipe.updates; ++update)
        touchpad_event(window, item, Qt::ScrollUpdate, swipe.pixel, next_stamp(swipe.spacing));
    return number(item, "contentY");
}

void lift(QQuickWindow* window, QQuickItem* item, const Swipe& swipe) {
    touchpad_event(window, item, Qt::ScrollEnd, QPoint(), next_stamp(swipe.lift));
}

// The filter installed on the application object for one test.
struct Installed {
    niratan::ui::WheelGlide glide;
    Installed() { QCoreApplication::instance()->installEventFilter(&glide); }
    ~Installed() { QCoreApplication::instance()->removeEventFilter(&glide); }
};

// Sends a notch down over the list at rest at the top and waits for its
// first frame.
bool start_glide(Scene& scene) {
    const QQuickItem* list = scene.list();
    notch_down(scene, list);
    return wait_until([list] { return number(list, "contentY") > 0; });
}

// A scene of kList that holds the list, or null.
std::unique_ptr<Scene> list_scene() {
    auto scene = make_scene(kList);
    return scene && scene->list() ? std::move(scene) : nullptr;
}

}  // namespace

void WheelGlideTest::deleting_the_view_mid_glide_is_safe() {
    Installed installed;
    auto scene = list_scene();
    QVERIFY(scene);
    QPointer<QQuickItem> list = scene->list();
    QVERIFY(start_glide(*scene));
    scene->window.reset();
    QTest::qWait(50);
    QVERIFY(list.isNull());
}

void WheelGlideTest::deleting_the_view_mid_momentum_is_safe() {
    Installed installed;
    auto scene = list_scene();
    QVERIFY(scene);
    QPointer<QQuickItem> list = scene->list();
    const Swipe swipe;
    const double lifted = swipe_updates(scene->window.get(), list, swipe);
    lift(scene->window.get(), list, swipe);
    QVERIFY(wait_until([&] { return number(list, "contentY") > lifted + 50; }));
    scene->window.reset();
    QTest::qWait(50);
    QVERIFY(list.isNull());
}

int main(int argc, char* argv[]) {
    // The glide is measured at the real motion speed.
    qunsetenv("NIRATAN_MOTION_SCALE");
    QGuiApplication app(argc, argv);
    WheelGlideTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_wheel_glide.moc"
