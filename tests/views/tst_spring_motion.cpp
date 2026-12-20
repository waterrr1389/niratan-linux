// SPDX-License-Identifier: GPL-3.0-or-later
//
// The spring every interface motion runs on (src/views/motion): the closed
// form against the damped oscillator's known behaviour, and the `Spring`
// value source against the rules its header states.

#include "views/motion/spring_motion.h"
#include "views/motion/spring_solver.h"

#include <QAnimationDriver>
#include <QGuiApplication>
#include <QQmlProperty>
#include <QQuickItem>
#include <QSignalSpy>
#include <QTest>

#include <cmath>
#include <limits>

using niratan::ui::SpringMotion;
using namespace niratan::ui::motion;

class SpringMotionTest : public QObject {
    Q_OBJECT

   private slots:
    void critical_spring_settles_without_overshoot();
    void underdamped_spring_overshoots_then_settles();
    void overdamped_spring_never_crosses();
    void steps_compose_exactly();
    void velocity_is_the_derivative();
    void completion_places_the_property_at_rest();
    void retarget_moves_and_settles();
    void reversal_keeps_velocity();
    void disabled_spring_jumps();
    void reset_enters_from_a_value();
    void delay_holds_a_start_from_rest();
    void impulse_moves_from_rest_and_returns();
    void speed_divides_the_motion_factor();
    void faster_speed_runs_the_same_curve_in_fewer_frames();
    void speed_change_mid_flight_continues_smoothly();
};

namespace {

struct Fixture {
    QQuickItem item;
    SpringMotion spring;

    explicit Fixture(double initial, std::optional<double> to = std::nullopt) {
        item.setX(initial);
        spring.classBegin();
        spring.setTarget(QQmlProperty(&item, QStringLiteral("x")));
        if (to)
            spring.setTo(*to);
        spring.componentComplete();
    }
};

// Puts the interface animation speed back to 1 when a test function returns,
// so test order does not matter.
struct SpeedReset {
    ~SpeedReset() { niratan::ui::set_motion_speed(1); }
};

// An animation clock that moves only when the test says so, one frame of
// 16 ms at a time, so two runs see exactly the same frames. It is installed
// and removed while the animation timer is idle (the queued stop of an
// earlier run processed), so every run starts its time from zero.
class ManualDriver : public QAnimationDriver {
   public:
    ManualDriver() {
        settle();
        install();
    }
    ~ManualDriver() override {
        settle();
        uninstall();
    }

    void frame() {
        elapsed_ += kFrame;
        advanceAnimation();
    }
    qint64 elapsed() const override { return elapsed_; }

    static constexpr qint64 kFrame = 16;

   private:
    static void settle() {
        for (int pass = 0; pass < 3; ++pass)
            QCoreApplication::processEvents();
    }

    qint64 elapsed_ = 0;
};

// Starts a Smooth spring from 0 toward 100 and lets the animation timer pick
// it up, which takes queued calls; true once the manual clock drives it.
bool start_run(ManualDriver& driver, Fixture& fixture) {
    fixture.spring.setTo(100);
    for (int pass = 0; pass < 3; ++pass)
        QCoreApplication::processEvents();
    return driver.isRunning() && fixture.spring.isRunning();
}

// Advances `frames` frames and returns the position reached.
double run_frames(ManualDriver& driver, Fixture& fixture, int frames) {
    for (int frame = 0; frame < frames; ++frame)
        driver.frame();
    return fixture.item.x();
}

// Advances until the spring stops, up to a bound; returns the frame count.
int frames_to_rest(ManualDriver& driver, Fixture& fixture) {
    int frames = 0;
    while (fixture.spring.isRunning() && frames < 2000) {
        driver.frame();
        ++frames;
    }
    return frames;
}

}  // namespace

void SpringMotionTest::critical_spring_settles_without_overshoot() {
    SpringState state{100, 0};
    double previous = state.position;
    for (int frame = 0; frame < 120; ++frame) {
        state = advance(state, 0, kSmooth, 1.0 / 120);
        QVERIFY2(state.position >= 0, "a critically damped spring crossed its target");
        QVERIFY2(state.position <= previous, "a critically damped spring moved backwards");
        previous = state.position;
    }
    QVERIFY(settled(state, 0, kSmooth, 0.1));
}

void SpringMotionTest::underdamped_spring_overshoots_then_settles() {
    SpringState state{100, 0};
    double lowest = state.position;
    for (int frame = 0; frame < 240; ++frame) {
        state = advance(state, 0, kBouncy, 1.0 / 120);
        lowest = std::min(lowest, state.position);
    }
    QVERIFY2(lowest < -1, "the bouncy preset does not overshoot");
    QVERIFY(settled(state, 0, kBouncy, 0.1));
}

void SpringMotionTest::overdamped_spring_never_crosses() {
    const SpringParameters heavy{0.3, 1.6};
    SpringState state{-50, 0};
    for (int frame = 0; frame < 240; ++frame) {
        state = advance(state, 0, heavy, 1.0 / 120);
        QVERIFY(state.position <= 0);
    }
    QVERIFY(std::abs(state.position) < 0.5);
}

void SpringMotionTest::steps_compose_exactly() {
    for (const SpringParameters& parameters :
         {kSnappy, kSmooth, kBouncy, SpringParameters{0.3, 1.4}}) {
        const SpringState start{30, -400};
        const SpringState whole = advance(start, 5, parameters, 0.25);
        const SpringState split = advance(advance(start, 5, parameters, 0.1), 5, parameters, 0.15);
        QVERIFY(std::abs(whole.position - split.position) < 1e-9);
        QVERIFY(std::abs(whole.velocity - split.velocity) < 1e-7);
    }
}

void SpringMotionTest::velocity_is_the_derivative() {
    for (const SpringParameters& parameters :
         {kSnappy, kSmooth, kBouncy, SpringParameters{0.3, 1.4}}) {
        const SpringState start{80, 120};
        const double h = 1e-6;
        const SpringState at = advance(start, 0, parameters, 0.07);
        const SpringState later = advance(start, 0, parameters, 0.07 + h);
        const double numeric = (later.position - at.position) / h;
        QVERIFY2(std::abs(numeric - at.velocity) < 1e-2 * std::max(1.0, std::abs(at.velocity)),
                 "the closed-form velocity is not the derivative of the position");
    }
}

void SpringMotionTest::completion_places_the_property_at_rest() {
    Fixture given(0, 40);
    QCOMPARE(given.item.x(), 40.0);
    QVERIFY(!given.spring.isRunning());

    Fixture adopted(25);
    QCOMPARE(adopted.spring.to(), 25.0);
    QVERIFY(!adopted.spring.isRunning());
}

void SpringMotionTest::retarget_moves_and_settles() {
    Fixture fixture(0, 0);
    fixture.spring.setTo(100);
    QVERIFY(fixture.spring.isRunning());
    QTRY_VERIFY(fixture.item.x() > 0 && fixture.item.x() < 100);
    QTRY_VERIFY_WITH_TIMEOUT(!fixture.spring.isRunning(), 3000);
    QCOMPARE(fixture.item.x(), 100.0);
    QCOMPARE(fixture.spring.velocity(), 0.0);
}

void SpringMotionTest::reversal_keeps_velocity() {
    Fixture fixture(0, 0);
    fixture.spring.setTo(200);
    QTRY_VERIFY(fixture.item.x() > 40);
    const double velocity = fixture.spring.velocity();
    const double position = fixture.item.x();
    QVERIFY(velocity > 0);
    fixture.spring.setTo(0);
    QCOMPARE(fixture.spring.velocity(), velocity);
    QCOMPARE(fixture.item.x(), position);
    QTRY_VERIFY_WITH_TIMEOUT(!fixture.spring.isRunning(), 3000);
    QCOMPARE(fixture.item.x(), 0.0);
}

void SpringMotionTest::disabled_spring_jumps() {
    Fixture fixture(0, 0);
    fixture.spring.setTo(100);
    QVERIFY(fixture.spring.isRunning());
    fixture.spring.setEnabled(false);
    QVERIFY(!fixture.spring.isRunning());
    QCOMPARE(fixture.item.x(), 100.0);
    fixture.spring.setTo(-30);
    QVERIFY(!fixture.spring.isRunning());
    QCOMPARE(fixture.item.x(), -30.0);
}

void SpringMotionTest::reset_enters_from_a_value() {
    Fixture fixture(0, 1);
    fixture.spring.reset(0);
    QCOMPARE(fixture.item.x(), 0.0);
    QVERIFY(fixture.spring.isRunning());
    QTRY_VERIFY_WITH_TIMEOUT(!fixture.spring.isRunning(), 3000);
    QCOMPARE(fixture.item.x(), 1.0);
}

void SpringMotionTest::delay_holds_a_start_from_rest() {
    Fixture fixture(0, 0);
    fixture.spring.setDelay(250);
    fixture.spring.setTo(100);
    QTest::qWait(120);
    QCOMPARE(fixture.item.x(), 0.0);
    QTRY_VERIFY_WITH_TIMEOUT(fixture.item.x() > 0, 1000);
    QTRY_VERIFY_WITH_TIMEOUT(!fixture.spring.isRunning(), 3000);
    QCOMPARE(fixture.item.x(), 100.0);
}

void SpringMotionTest::impulse_moves_from_rest_and_returns() {
    Fixture fixture(10, 10);
    fixture.spring.impulse(300);
    QVERIFY(fixture.spring.isRunning());
    QTRY_VERIFY(fixture.item.x() > 10);
    QTRY_VERIFY_WITH_TIMEOUT(!fixture.spring.isRunning(), 3000);
    QCOMPARE(fixture.item.x(), 10.0);
}

// The factor is NIRATAN_MOTION_SCALE (unset here) divided by the speed, which
// is clamped to 0.5..2 and ignores values that are not a positive number.
void SpringMotionTest::speed_divides_the_motion_factor() {
    using niratan::ui::motion_scale;
    using niratan::ui::motion_speed;
    using niratan::ui::set_motion_speed;
    SpeedReset reset;
    QCOMPARE(motion_speed(), 1.0);
    QCOMPARE(motion_scale(), 1.0);
    set_motion_speed(2);
    QCOMPARE(motion_speed(), 2.0);
    QCOMPARE(motion_scale(), 0.5);
    set_motion_speed(0.5);
    QCOMPARE(motion_scale(), 2.0);
    set_motion_speed(4);
    QCOMPARE(motion_speed(), 2.0);
    QCOMPARE(motion_scale(), 0.5);
    set_motion_speed(0);
    QCOMPARE(motion_scale(), 0.5);
    set_motion_speed(-1);
    QCOMPARE(motion_scale(), 0.5);
    set_motion_speed(std::numeric_limits<double>::quiet_NaN());
    QCOMPARE(motion_scale(), 0.5);
    set_motion_speed(std::numeric_limits<double>::infinity());
    QCOMPARE(motion_scale(), 0.5);
    set_motion_speed(1);
    QCOMPARE(motion_scale(), 1.0);
}

// At speed 2 a spring covers in N frames what it covers in 2N at speed 1,
// and comes to rest sooner.
void SpringMotionTest::faster_speed_runs_the_same_curve_in_fewer_frames() {
    SpeedReset reset;
    constexpr int kFrames = 6;
    double normal_position = 0;
    int normal_rest = 0;
    {
        ManualDriver driver;
        Fixture fixture(0, 0);
        QVERIFY(start_run(driver, fixture));
        normal_position = run_frames(driver, fixture, 2 * kFrames);
        normal_rest = 2 * kFrames + frames_to_rest(driver, fixture);
        QVERIFY(!fixture.spring.isRunning());
        QCOMPARE(fixture.item.x(), 100.0);
    }
    niratan::ui::set_motion_speed(2);
    {
        ManualDriver driver;
        Fixture fixture(0, 0);
        QVERIFY(start_run(driver, fixture));
        const double fast_position = run_frames(driver, fixture, kFrames);
        QVERIFY(fast_position > 0 && fast_position < 100);
        QCOMPARE(fast_position, normal_position);
        const int fast_rest = kFrames + frames_to_rest(driver, fixture);
        QVERIFY(!fixture.spring.isRunning());
        QCOMPARE(fixture.item.x(), 100.0);
        QVERIFY2(fast_rest < normal_rest, "a faster speed did not settle in fewer frames");
    }
}

// A speed change keeps the running spring's position and velocity: the next
// frame moves on toward the target instead of jumping, and the run ends at
// rest there.
void SpringMotionTest::speed_change_mid_flight_continues_smoothly() {
    SpeedReset reset;
    ManualDriver driver;
    Fixture fixture(0, 0);
    QVERIFY(start_run(driver, fixture));
    const double before = run_frames(driver, fixture, 5);
    const double velocity = fixture.spring.velocity();
    QVERIFY(before > 0 && before < 100);
    QVERIFY(velocity > 0);
    niratan::ui::set_motion_speed(2);
    const double after = run_frames(driver, fixture, 1);
    QVERIFY2(after > before && after < 100, "the spring jumped when the speed changed");
    // One 16 ms frame at speed 2 is 32 ms of the spring's own time, taken
    // from the position and velocity it had.
    const SpringState expected =
        advance({before, velocity}, 100, kSmooth, 2.0 * ManualDriver::kFrame / 1000);
    QCOMPARE(after, expected.position);
    frames_to_rest(driver, fixture);
    QVERIFY(!fixture.spring.isRunning());
    QCOMPARE(fixture.item.x(), 100.0);
    QCOMPARE(fixture.spring.velocity(), 0.0);
}

int main(int argc, char** argv) {
    qunsetenv("NIRATAN_MOTION_SCALE");
    QGuiApplication app(argc, argv);
    SpringMotionTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_spring_motion.moc"
