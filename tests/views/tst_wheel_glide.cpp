// SPDX-License-Identifier: GPL-3.0-or-later
//
// WheelGlide (src/views/motion/wheel_glide.h) against the rules its header
// states: a mouse wheel notch on a Flickable glides on a spring to exactly
// the position Qt's own wheel move (QQuickFlickable::wheelEvent, the
// wheelScrollLines * 24 px "moveBy" path) reaches, notches mid-glide add up,
// the target is clamped to the content bounds, and every event the glide
// does not own (touchpad pixelDelta, Ctrl, items that take the wheel, a
// list that does not move) reaches Qt and the items beneath as without it.
// "Qt's own result" is the same event on an identical fresh scene with no
// glide installed, measured in the same test once `moving` is false.

#include "views/motion/wheel_glide.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QMetaMethod>
#include <QPointer>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <vector>

class WheelGlideTest : public QObject {
    Q_OBJECT

   private slots:
    void notch_settles_at_qt_result_through_frames();
    void notch_starts_and_ends_one_movement();
    void notch_mid_glide_adds_a_distance();
    void notches_clamp_at_the_end_and_pass_on();
    void bounds_include_margins_and_header();
    void touchpad_scrolls_one_to_one();
    void wheel_consumer_above_keeps_the_notch_data();
    void wheel_consumer_above_keeps_the_notch();
    void ctrl_notch_is_left_to_qt();
    void non_interactive_list_passes_the_notch_on();
    void inner_list_at_end_glides_the_outer();
    void horizontal_list_glides_its_axis_only();
    void outside_move_ends_the_glide();
    void touchpad_mid_glide_ends_it();
    void deleting_the_view_mid_glide_is_safe();
};

namespace {

// A ListView named "list" filling the window with `extra` among its
// properties and children; `count` delegates as `delegate` draws them.
QByteArray list_qml(const QByteArray& extra = {}, int count = 100,
                    const QByteArray& delegate = "Item { width: 400; height: 40 }") {
    return "ListView {\n objectName: \"list\"\n anchors.fill: parent\n model: " +
        QByteArray::number(count) + "\n delegate: " + delegate + "\n" + extra + "\n}\n";
}

// 100 delegates 40 px high in a 400 px viewport: content 4000, end 3600.
const QByteArray kList = list_qml();

constexpr int kTimeout = 5000;

// A window of 400 x 400 from `body`, with a `wheels` counter on its root.
struct Scene {
    QQmlEngine engine;
    std::unique_ptr<QQuickWindow> window;

    QQuickItem* item(const char* name) const {
        return window ? window->findChild<QQuickItem*>(QString::fromLatin1(name)) : nullptr;
    }
    QQuickItem* list() const { return item("list"); }
};

std::unique_ptr<Scene> make_scene(const QByteArray& body) {
    auto scene = std::make_unique<Scene>();
    QQmlComponent component(&scene->engine);
    component.setData("import QtQuick\nWindow {\n id: root\n width: 400\n height: 400\n"
                      " visible: true\n property int wheels: 0\n" +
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

bool moving(const QObject* flickable) {
    return flickable->property("moving").toBool();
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

// Waits until the flickable stops moving, then a little longer so a late
// write or signal would show.
bool wait_rest(const QObject* flickable) {
    if (!wait_until([flickable] { return !moving(flickable); }))
        return false;
    QTest::qWait(50);
    return !moving(flickable);
}

ulong next_stamp() {
    static ulong stamp = 100000;
    return stamp += 120;
}

QPointF centre_of(const QQuickItem* item) {
    return item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
}

// Sends one wheel event to the window over `item`; returns whether it ended
// accepted.
bool wheel(QQuickWindow* window, const QQuickItem* item, QPoint angle,
           Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
    const QPointF at = centre_of(item);
    QWheelEvent event(at, window->mapToGlobal(at), QPoint(), angle, Qt::NoButton, modifiers,
                      Qt::NoScrollPhase, false);
    event.setTimestamp(next_stamp());
    QCoreApplication::sendEvent(window, &event);
    return event.isAccepted();
}

bool notch_down(const Scene& scene, const QQuickItem* over) {
    return wheel(scene.window.get(), over, QPoint(0, -120));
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

void touchpad_event(QQuickWindow* window, const QQuickItem* item, Qt::ScrollPhase phase,
                    QPoint pixel) {
    const QPointF at = centre_of(item);
    QWheelEvent event(at, window->mapToGlobal(at), pixel, pixel, Qt::NoButton, Qt::NoModifier,
                      phase, false, Qt::MouseEventSynthesizedBySystem, touchpad());
    event.setTimestamp(next_stamp());
    QCoreApplication::sendEvent(window, &event);
}

// The contentY of the list when a touchpad gesture over it begins, right
// after its updates and after it ended and the list came to rest.
struct Gesture {
    double before = 0;
    double after_update = 0;
    double settled = 0;
};

std::optional<Gesture> touchpad_gesture(const Scene& scene) {
    QQuickWindow* window = scene.window.get();
    QQuickItem* list = scene.list();
    Gesture gesture;
    touchpad_event(window, list, Qt::ScrollBegin, QPoint());
    gesture.before = number(list, "contentY");
    // Qt's drag takes its start offset from the first updates, so the content
    // follows the fingers from a later one on.
    for (int update = 0; update < 4; ++update)
        touchpad_event(window, list, Qt::ScrollUpdate, QPoint(0, -20));
    gesture.after_update = number(list, "contentY");
    touchpad_event(window, list, Qt::ScrollEnd, QPoint());
    if (!wait_rest(list))
        return std::nullopt;
    gesture.settled = number(list, "contentY");
    return gesture;
}

// Runs `act` on a fresh scene of `body` with no glide installed and returns
// `property` of the item named `name` once it rests.
std::optional<double> qt_result(const QByteArray& body, const std::function<void(Scene&)>& act,
                                const char* property = "contentY", const char* name = "list") {
    auto scene = make_scene(body);
    if (!scene || !scene->item(name))
        return std::nullopt;
    act(*scene);
    if (!wait_rest(scene->item(name)))
        return std::nullopt;
    return number(scene->item(name), property);
}

// Sends notches down over the list, letting each settle, until one is left
// unaccepted; the position it stops at, or nothing when it never stops.
std::optional<double> notch_until_stopped(Scene& scene) {
    QQuickItem* list = scene.list();
    for (int notch = 0; notch < 60; ++notch) {
        const bool accepted = notch_down(scene, list);
        if (!wait_rest(list))
            return std::nullopt;
        if (!accepted)
            return number(list, "contentY");
    }
    return std::nullopt;
}

// The filter installed on the application object for one test.
struct Installed {
    niratan::ui::WheelGlide glide;
    Installed() { QCoreApplication::instance()->installEventFilter(&glide); }
    ~Installed() { QCoreApplication::instance()->removeEventFilter(&glide); }
};

void one_notch(Scene& scene) {
    notch_down(scene, scene.list());
}

// Where one notch down moves the list of kList with no glide installed, or
// nothing when it does not move.
std::optional<double> one_notch_distance() {
    const auto distance = qt_result(kList, one_notch);
    return distance && *distance > 0 ? distance : std::nullopt;
}

// Counts the movements a flickable starts and ends.
struct Movement {
    QSignalSpy started;
    QSignalSpy ended;
    explicit Movement(QQuickItem* flickable)
        : started(flickable, SIGNAL(movementStarted())), ended(flickable, SIGNAL(movementEnded())) {
    }
};

// Sends a notch down over the list at rest at the top and waits for its
// first frame.
bool start_glide(Scene& scene) {
    const QQuickItem* list = scene.list();
    notch_down(scene, list);
    return wait_until([list] { return number(list, "contentY") > 0; });
}

// Whether, with no glide installed, a notch down over the list of `body`
// ends unaccepted.
bool qt_leaves_the_notch(const QByteArray& body) {
    bool accepted = true;
    return qt_result(body, [&accepted](Scene& s) { accepted = notch_down(s, s.list()); }) &&
        !accepted;
}

// A scene of `body` that holds the list, or null.
std::unique_ptr<Scene> list_scene(const QByteArray& body = kList) {
    auto scene = make_scene(body);
    return scene && scene->list() ? std::move(scene) : nullptr;
}

}  // namespace

// Every value a property of `object` takes, in order, from construction on.
class Recorder : public QObject {
    Q_OBJECT

   public:
    Recorder(QObject* object, const char* property) : object_(object), property_(property) {
        const QMetaObject* meta = object->metaObject();
        const QMetaMethod notify = meta->property(meta->indexOfProperty(property)).notifySignal();
        QObject::connect(object, notify, this,
                         metaObject()->method(metaObject()->indexOfSlot("sample()")));
    }

    std::vector<double> values;

    bool never_decreasing() const { return std::is_sorted(values.begin(), values.end()); }
    // How many distinct values lie strictly between `from` and `to`.
    int intermediates(double from, double to) const {
        std::set<double> seen;
        for (double value : values)
            if (value > std::min(from, to) && value < std::max(from, to))
                seen.insert(value);
        return int(seen.size());
    }

   public slots:
    void sample() { values.push_back(object_->property(property_).toDouble()); }

   private:
    QObject* object_;
    const char* property_;
};

void WheelGlideTest::notch_settles_at_qt_result_through_frames() {
    const auto expected = qt_result(kList, one_notch);
    QVERIFY(expected);
    QVERIFY(*expected > 0);

    Installed installed;
    auto scene = list_scene();
    QVERIFY(scene);
    QQuickItem* list = scene->list();
    Recorder frames(list, "contentY");
    QVERIFY(notch_down(*scene, list));
    QVERIFY(wait_rest(list));

    QCOMPARE(number(list, "contentY"), *expected);
    QVERIFY2(frames.intermediates(0, *expected) >= 3, "the notch jumped instead of gliding");
    QVERIFY2(frames.never_decreasing(), "a frame went backwards");
}

void WheelGlideTest::notch_starts_and_ends_one_movement() {
    Installed installed;
    auto scene = list_scene();
    QVERIFY(scene);
    QQuickItem* list = scene->list();
    Movement movement(list);

    notch_down(*scene, list);
    QVERIFY(list->property("moving").toBool());
    QVERIFY(list->property("movingVertically").toBool());
    QCOMPARE(movement.started.count(), 1);
    QVERIFY(!list->property("flicking").toBool());

    QVERIFY(wait_rest(list));
    QTest::qWait(100);
    QCOMPARE(movement.started.count(), 1);
    QCOMPARE(movement.ended.count(), 1);
    QVERIFY(!list->property("flicking").toBool());
}

void WheelGlideTest::notch_mid_glide_adds_a_distance() {
    const auto single = one_notch_distance();
    QVERIFY(single);

    Installed installed;
    auto scene = list_scene();
    QVERIFY(scene);
    QQuickItem* list = scene->list();
    Movement movement(list);
    Recorder frames(list, "contentY");

    QVERIFY(start_glide(*scene));
    QVERIFY2(number(list, "contentY") < *single, "the first notch arrived before the second");
    notch_down(*scene, list);
    QVERIFY(wait_rest(list));

    QCOMPARE(number(list, "contentY"), 2 * *single);
    QCOMPARE(movement.started.count(), 1);
    QCOMPARE(movement.ended.count(), 1);
    QVERIFY2(frames.never_decreasing(), "a frame went backwards");
}

void WheelGlideTest::notches_clamp_at_the_end_and_pass_on() {
    const auto single = one_notch_distance();
    QVERIFY(single);

    Installed installed;
    auto scene = list_scene();
    QVERIFY(scene);
    QQuickItem* list = scene->list();
    const double end = number(list, "originY") + number(list, "contentHeight") - list->height();
    QCOMPARE(end, 3600.0);
    list->setProperty("contentY", end - 2 * *single);
    QVERIFY(wait_rest(list));

    Recorder frames(list, "contentY");
    for (int notch = 0; notch < 5; ++notch)
        notch_down(*scene, list);
    QVERIFY(wait_rest(list));
    QCOMPARE(number(list, "contentY") + list->height(),
             number(list, "originY") + number(list, "contentHeight"));
    for (double value : frames.values)
        QVERIFY2(value <= end, "a frame went past the end");

    QVERIFY2(!notch_down(*scene, list), "a notch at the end was accepted");
    QTest::qWait(300);
    QCOMPARE(number(list, "contentY"), end);

    list->setProperty("contentY", 0);
    QVERIFY(wait_rest(list));
    QVERIFY2(!wheel(scene->window.get(), list, QPoint(0, 120)), "a notch at the top was accepted");
    QTest::qWait(300);
    QCOMPARE(number(list, "contentY"), 0.0);
}

void WheelGlideTest::bounds_include_margins_and_header() {
    const QByteArray body = list_qml(R"(
        topMargin: 30
        bottomMargin: 50
        boundsBehavior: Flickable.StopAtBounds
        header: Item { width: 400; height: 60 })",
                                     20);
    std::optional<double> expected;
    QVERIFY(qt_result(body, [&expected](Scene& s) { expected = notch_until_stopped(s); }));
    QVERIFY(expected);

    Installed installed;
    auto scene = list_scene(body);
    QVERIFY(scene);
    const auto reached = notch_until_stopped(*scene);
    QVERIFY(reached);
    QCOMPARE(*reached, *expected);
}

void WheelGlideTest::touchpad_scrolls_one_to_one() {
    std::optional<Gesture> expected;
    QVERIFY(qt_result(kList, [&expected](Scene& s) { expected = touchpad_gesture(s); }));
    QVERIFY(expected);
    QVERIFY(expected->after_update > 0);

    Installed installed;
    auto scene = list_scene();
    QVERIFY(scene);
    const auto gesture = touchpad_gesture(*scene);
    QVERIFY(gesture);
    QCOMPARE(gesture->after_update, expected->after_update);
    QCOMPARE(gesture->settled, expected->settled);
}

void WheelGlideTest::wheel_consumer_above_keeps_the_notch_data() {
    QTest::addColumn<QByteArray>("consumer");
    QTest::newRow("mouse area") << QByteArray(R"(
        MouseArea {
            anchors.fill: parent
            onWheel: (event) => { root.wheels++; event.accepted = true }
        })");
    QTest::newRow("wheel handler") << QByteArray(R"(
        Item {
            anchors.fill: parent
            WheelHandler { target: null; onWheel: root.wheels++ }
        })");
}

void WheelGlideTest::wheel_consumer_above_keeps_the_notch() {
    QFETCH(QByteArray, consumer);
    Installed installed;
    auto scene = list_scene(kList + consumer);
    QVERIFY(scene);
    QQuickItem* list = scene->list();

    notch_down(*scene, list);
    QTest::qWait(300);
    QCOMPARE(scene->window->property("wheels").toInt(), 1);
    QCOMPARE(number(list, "contentY"), 0.0);
}

void WheelGlideTest::ctrl_notch_is_left_to_qt() {
    const QByteArray body = list_qml(R"(
        WheelHandler {
            target: null
            acceptedModifiers: Qt.ControlModifier
            onWheel: root.wheels++
        })");
    const auto ctrl_notch = [](Scene& s) {
        wheel(s.window.get(), s.list(), QPoint(0, -120), Qt::ControlModifier);
    };
    int expected_wheels = -1;
    const auto expected = qt_result(body, [&](Scene& s) {
        ctrl_notch(s);
        expected_wheels = s.window->property("wheels").toInt();
    });
    QVERIFY(expected);

    Installed installed;
    auto scene = list_scene(body);
    QVERIFY(scene);
    ctrl_notch(*scene);
    QCOMPARE(scene->window->property("wheels").toInt(), expected_wheels);
    QVERIFY(wait_rest(scene->list()));
    QCOMPARE(number(scene->list(), "contentY"), *expected);
}

void WheelGlideTest::non_interactive_list_passes_the_notch_on() {
    const QByteArray body = list_qml("interactive: false");
    QVERIFY(qt_leaves_the_notch(body));

    Installed installed;
    auto scene = list_scene(body);
    QVERIFY(scene);
    QVERIFY2(!notch_down(*scene, scene->list()), "a list that does not move took the notch");
    QTest::qWait(300);
    QCOMPARE(number(scene->list(), "contentY"), 0.0);
}

void WheelGlideTest::inner_list_at_end_glides_the_outer() {
    const QByteArray body = R"(
        Flickable {
            objectName: "outer"
            anchors.fill: parent
            contentHeight: 2000
            ListView {
                objectName: "list"
                width: 400
                height: 400
                model: 100
                delegate: Item { width: 400; height: 40 }
            }
        })";
    const auto at_end_notch = [](Scene& s) {
        s.list()->setProperty("contentY", 3600);
        notch_down(s, s.list());
    };
    const auto expected = qt_result(body, at_end_notch, "contentY", "outer");
    QVERIFY(expected);
    QVERIFY(*expected > 0);

    Installed installed;
    auto scene = make_scene(body);
    QVERIFY(scene && scene->list() && scene->item("outer"));
    QQuickItem* outer = scene->item("outer");
    Recorder frames(outer, "contentY");
    at_end_notch(*scene);
    QVERIFY(wait_rest(outer));
    QVERIFY(wait_rest(scene->list()));
    QCOMPARE(number(outer, "contentY"), *expected);
    QVERIFY2(frames.intermediates(0, *expected) >= 3, "the outer jumped instead of gliding");
    QCOMPARE(number(scene->list(), "contentY"), 3600.0);
}

void WheelGlideTest::horizontal_list_glides_its_axis_only() {
    const QByteArray body =
        list_qml("orientation: ListView.Horizontal", 100, "Item { width: 40; height: 400 }");
    const auto sideways = [](Scene& s) { wheel(s.window.get(), s.list(), QPoint(-120, 0)); };
    const auto expected = qt_result(body, sideways, "contentX");
    QVERIFY(expected);
    QVERIFY(*expected > 0);
    QVERIFY(qt_leaves_the_notch(body));

    Installed installed;
    auto scene = list_scene(body);
    QVERIFY(scene);
    QQuickItem* list = scene->list();
    Recorder frames(list, "contentX");
    sideways(*scene);
    QVERIFY(wait_rest(list));
    QCOMPARE(number(list, "contentX"), *expected);
    QVERIFY2(frames.intermediates(0, *expected) >= 3, "the notch jumped instead of gliding");

    auto fresh = list_scene(body);
    QVERIFY(fresh);
    QVERIFY2(!notch_down(*fresh, fresh->list()), "a vertical notch on a horizontal list was taken");
    QTest::qWait(300);
    QCOMPARE(number(fresh->list(), "contentX"), 0.0);
    QCOMPARE(number(fresh->list(), "contentY"), 0.0);
}

void WheelGlideTest::outside_move_ends_the_glide() {
    Installed installed;
    auto scene = list_scene();
    QVERIFY(scene);
    QQuickItem* list = scene->list();
    Movement movement(list);

    QVERIFY(start_glide(*scene));
    list->setProperty("contentY", 0);
    QTest::qWait(400);
    QCOMPARE(number(list, "contentY"), 0.0);
    QVERIFY(!moving(list));
    QCOMPARE(movement.ended.count(), 1);
}

void WheelGlideTest::touchpad_mid_glide_ends_it() {
    std::optional<Gesture> reference;
    QVERIFY(qt_result(kList, [&reference](Scene& s) { reference = touchpad_gesture(s); }));
    QVERIFY(reference);
    const double step = reference->after_update - reference->before;
    QVERIFY(step > 0);

    Installed installed;
    auto scene = list_scene();
    QVERIFY(scene);
    QQuickItem* list = scene->list();
    QVERIFY(start_glide(*scene));

    const auto gesture = touchpad_gesture(*scene);
    QVERIFY(gesture);
    QVERIFY(gesture->before > 0);
    QCOMPARE(gesture->after_update - gesture->before, step);
    // Qt's fixup at ScrollEnd moves a fractional position to a whole pixel.
    const double one_to_one = gesture->before + (reference->settled - reference->before);
    QVERIFY(std::abs(gesture->settled - one_to_one) < 1);
    QCOMPARE(gesture->settled, std::round(gesture->settled));
    QTest::qWait(300);
    QCOMPARE(number(list, "contentY"), gesture->settled);
}

void WheelGlideTest::deleting_the_view_mid_glide_is_safe() {
    Installed installed;
    auto scene = list_scene();
    QVERIFY(scene);
    QPointer<QQuickItem> list = scene->list();
    QVERIFY(start_glide(*scene));
    scene->window.reset();
    QTest::qWait(400);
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
